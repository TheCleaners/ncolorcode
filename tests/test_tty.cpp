// SPDX-License-Identifier: MIT
//
// Pseudo-terminal smoke test (docs/ux.md §8): runs the real binary in a pty,
// types at it, and checks the terminal is set up and restored, the screen is
// drawn, resizes redraw, and settings are saved on exit.

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <charconv>
#include <format>
#include <vector>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <poll.h>
// forkpty(): <pty.h> on Linux, <util.h> on NetBSD/OpenBSD/macOS,
// <libutil.h> on FreeBSD; libutil everywhere but macOS.
#if __has_include(<pty.h>)
#include <pty.h>
#elif __has_include(<util.h>)
#include <util.h>
#else
#include <libutil.h>
#endif
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

// Just enough of a terminal to know what's on screen: cursor positioning
// (CUP), clear (ED 2) and text; colours and modes are ignored.
class Screen {
public:
    void feed(std::string_view bytes)
    {
        m_pending += bytes;
        std::size_t i = 0;
        while (i < m_pending.size()) {
            const char c = m_pending[i];
            if (c == '\x1b') {
                if (i + 1 >= m_pending.size())
                    break;
                if (m_pending[i + 1] == '[') {
                    std::size_t j = i + 2;
                    while (j < m_pending.size() && (m_pending[j] < 0x40 || m_pending[j] > 0x7e))
                        ++j;
                    if (j >= m_pending.size())
                        break;
                    csi(std::string_view(m_pending).substr(i + 2, j - i - 2), m_pending[j]);
                    i = j + 1;
                } else if (m_pending[i + 1] == ']') { // OSC ... BEL
                    const auto bel = m_pending.find('\x07', i);
                    if (bel == std::string::npos)
                        break;
                    i = bel + 1;
                } else {
                    i += 2;
                }
                continue;
            }
            std::size_t n = 1;
            const auto u = static_cast<unsigned char>(c);
            if (u >= 0xF0U) n = 4; else if (u >= 0xE0U) n = 3; else if (u >= 0xC0U) n = 2;
            if (i + n > m_pending.size())
                break;
            put(m_pending.substr(i, n));
            i += n;
        }
        m_pending.erase(0, i);
    }

    [[nodiscard]] std::string text() const
    {
        std::string out;
        for (const auto &row : m_rows) {
            for (const auto &cell : row)
                out += cell;
            out += '\n';
        }
        return out;
    }

private:
    void csi(std::string_view params, char final)
    {
        if (final == 'H') {
            int row = 1;
            int col = 1;
            const auto semi = params.find(';');
            const std::string_view r = params.substr(0, semi);
            std::from_chars(r.data(), r.data() + r.size(), row);
            if (semi != std::string_view::npos) {
                const std::string_view cc = params.substr(semi + 1);
                std::from_chars(cc.data(), cc.data() + cc.size(), col);
            }
            m_y = row - 1;
            m_x = col - 1;
        } else if (final == 'J' && params == "2") {
            m_rows.clear();
        }
    }

    void put(const std::string &ch)
    {
        if (m_y < 0 || m_x < 0)
            return;
        if (static_cast<std::size_t>(m_y) >= m_rows.size())
            m_rows.resize(static_cast<std::size_t>(m_y) + 1);
        auto &row = m_rows[static_cast<std::size_t>(m_y)];
        if (static_cast<std::size_t>(m_x) >= row.size())
            row.resize(static_cast<std::size_t>(m_x) + 1, " ");
        row[static_cast<std::size_t>(m_x)] = ch;
        ++m_x;
    }

    std::vector<std::vector<std::string>> m_rows;
    std::string m_pending;
    int m_x = 0;
    int m_y = 0;
};

class PtyProcess {
public:
    explicit PtyProcess(const std::filesystem::path &configHome)
    {
        // Not const: NetBSD's forkpty() takes a non-const winsize *.
        winsize ws{.ws_row = 24, .ws_col = 80, .ws_xpixel = 0, .ws_ypixel = 0}; // NOLINT(misc-const-correctness)
        m_pid = ::forkpty(&m_fd, nullptr, nullptr, &ws);
        if (m_pid == 0) {
            ::setenv("TERM", "xterm-256color", 1);    // NOLINT(concurrency-mt-unsafe)
            ::setenv("COLORTERM", "truecolor", 1);    // NOLINT(concurrency-mt-unsafe)
            ::setenv("LC_ALL", "C.UTF-8", 1);         // NOLINT(concurrency-mt-unsafe)
            ::setenv("XDG_CONFIG_HOME", configHome.c_str(), 1); // NOLINT(concurrency-mt-unsafe)
            ::unsetenv("NO_COLOR");                  // NOLINT(concurrency-mt-unsafe)
            ::unsetenv("NCOLORCODE_COLOR");          // NOLINT(concurrency-mt-unsafe)
            ::execl(NCOLORCODE_BINARY, "nco", nullptr); // NOLINT(cppcoreguidelines-pro-type-vararg)
            ::_exit(127);
        }
    }

    PtyProcess(const PtyProcess &) = delete;
    PtyProcess &operator=(const PtyProcess &) = delete;
    PtyProcess(PtyProcess &&) = delete;
    PtyProcess &operator=(PtyProcess &&) = delete;

    ~PtyProcess()
    {
        if (m_pid > 0 && !m_reaped) {
            ::kill(m_pid, SIGKILL);
            ::waitpid(m_pid, nullptr, 0);
        }
        if (m_fd >= 0)
            ::close(m_fd);
    }

    [[nodiscard]] bool started() const { return m_pid > 0 && m_fd >= 0; }

    void send(std::string_view s) const { [[maybe_unused]] const auto n = ::write(m_fd, s.data(), s.size()); }

    // Read until `needle` has appeared in the output since `from`, or time out.
    bool waitFor(std::string_view needle, std::size_t from = 0, int timeoutMs = 10000)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (m_out.find(needle, from) == std::string::npos) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
            if (left <= 0)
                return false;
            pollfd p{.fd = m_fd, .events = POLLIN, .revents = 0};
            if (::poll(&p, 1, static_cast<int>(left)) <= 0)
                continue;
            std::array<char, 4096> buf{};
            const ssize_t n = ::read(m_fd, buf.data(), buf.size());
            if (n <= 0)
                return m_out.find(needle, from) != std::string::npos;
            m_out.append(buf.data(), static_cast<std::size_t>(n));
            m_screen.feed(std::string_view(buf.data(), static_cast<std::size_t>(n)));
        }
        return true;
    }

    // Read until `text` is visible on the emulated screen, or time out.
    bool waitForScreen(std::string_view text, int timeoutMs = 10000)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (m_screen.text().find(text) == std::string::npos) {
            if (std::chrono::steady_clock::now() > deadline)
                return false;
            waitFor("\x1b[never]", 0, 50);
        }
        return true;
    }

    [[nodiscard]] std::string screen() const { return m_screen.text(); }

    // Wait (up to 10 s) for exit; returns the exit status, or -1 after
    // killing a child that didn't exit.
    int wait()
    {
        // Drain output so the child never blocks writing to the pty.
        waitFor("\x1b[?1049l", 0, 10000);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        int status = 0;
        while (::waitpid(m_pid, &status, WNOHANG) == 0) {
            if (std::chrono::steady_clock::now() > deadline) {
                ::kill(m_pid, SIGKILL);
                ::waitpid(m_pid, &status, 0);
                m_reaped = true;
                return -1;
            }
            waitFor("\x1b[never]", 0, 50); // keep draining while waiting
        }
        m_reaped = true;
        return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    }

    void resize(unsigned short cols, unsigned short rows) const
    {
        winsize ws{.ws_row = rows, .ws_col = cols, .ws_xpixel = 0, .ws_ypixel = 0};
        ::ioctl(m_fd, TIOCSWINSZ, &ws); // NOLINT(cppcoreguidelines-pro-type-vararg)
    }

    void signal(int sig) const { ::kill(m_pid, sig); }

    [[nodiscard]] const std::string &output() const { return m_out; }

private:
    int         m_fd = -1;
    pid_t       m_pid = -1;
    bool        m_reaped = false;
    std::string m_out;
    Screen      m_screen;
};

std::filesystem::path tempDir(std::string_view name)
{
    auto dir = std::filesystem::temp_directory_path() / std::format("ncolorcode-test-{}-{}", name, ::getpid());
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

} // namespace

TEST_CASE("tty: draw, type, copy, resize, quit, restore", "[tty]")
{
    const auto dir = tempDir("session");
    PtyProcess p(dir);
    REQUIRE(p.started());
    REQUIRE(p.waitFor("\x1b[?1049h"));         // alternate screen
    REQUIRE(p.waitForScreen("ncolorcode"));
    REQUIRE(p.waitForScreen("[ Bands ]"));

    std::size_t mark = 0;
    p.send("472g");
    CHECK(p.waitForScreen("4.7 kΩ ±5%"));
    INFO(p.screen());

    mark = p.output().size();
    p.send("y");
    CHECK(p.waitFor("\x1b]52;c;", mark));        // OSC 52 copy

    mark = p.output().size();
    p.resize(100, 30);
    CHECK(p.waitFor("\x1b[2J", mark));          // full redraw after SIGWINCH

    // Click the Marking tab (columns 24-34 of the top row) with an SGR
    // mouse report, as the terminal would send it.
    CHECK(p.output().find("\x1b[?1006h") != std::string::npos); // mouse reporting on
    p.send("\x1b[<0;29;1M\x1b[<0;29;1m");
    CHECK(p.waitForScreen("Marking ▸"));

    p.send("\x03");                              // Ctrl-C quits
    CHECK(p.wait() == 0);
    CHECK(p.output().find("\x1b[?1049l") != std::string::npos); // left the alternate screen
    CHECK(p.output().find("\x1b[?25h") != std::string::npos);   // cursor back
    CHECK(p.output().find("\x1b[?1000l") != std::string::npos); // mouse reporting off

    const std::ifstream cfg(dir / "ncolorcode" / "config");
    std::stringstream ss;
    ss << cfg.rdbuf();
    CHECK(ss.str().find("screen = marking") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST_CASE("tty: SIGTERM restores the terminal", "[tty]")
{
    const auto dir = tempDir("term");
    PtyProcess p(dir);
    REQUIRE(p.started());
    REQUIRE(p.waitForScreen("[ Bands ]"));
    p.signal(SIGTERM);
    CHECK(p.wait() == 0);
    CHECK(p.output().find("\x1b[?1049l") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST_CASE("tty: a lone Esc is a key, not a hang", "[tty]")
{
    const auto dir = tempDir("esc");
    PtyProcess p(dir);
    REQUIRE(p.started());
    REQUIRE(p.waitForScreen("[ Bands ]"));
    p.send("?");
    REQUIRE(p.waitForScreen("─ Help "));
    // ESC on its own (a real terminal sends ESC q together only for Alt-q):
    // after the short timeout it closes the overlay, which redraws the
    // screen under it.
    p.send("\x1b");
    REQUIRE(p.waitForScreen("1st digit"));
    p.send("q");
    CHECK(p.wait() == 0);
    std::filesystem::remove_all(dir);
}
