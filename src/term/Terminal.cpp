// SPDX-License-Identifier: MIT
#include "term/Terminal.h"

#include <array>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <format>

#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace ncc::term {

namespace {

// Alternate screen, hide the cursor, no autowrap (so the bottom-right cell
// doesn't scroll), and their reverse.
constexpr std::string_view kEnter = "\x1b[?1049h\x1b[?25l\x1b[?7l\x1b[2J";
constexpr std::string_view kLeave = "\x1b[0m\x1b[?7h\x1b[?25h\x1b[?1049l";
// Button presses/releases and the wheel, reported as CSI < b ; x ; y M/m.
constexpr std::string_view kMouseOn = "\x1b[?1000h\x1b[?1006h";
constexpr std::string_view kMouseOff = "\x1b[?1006l\x1b[?1000l";

std::array<int, 2> g_sigPipe{-1, -1}; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): signal handler state

extern "C" void onSignal(int sig)
{
    const int saved = errno;
    const auto b = static_cast<unsigned char>(sig);
    [[maybe_unused]] const ssize_t n = ::write(g_sigPipe[1], &b, 1);
    errno = saved;
}

void writeAll(int fd, std::string_view s) noexcept
{
    while (!s.empty()) {
        const ssize_t n = ::write(fd, s.data(), s.size());
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return;
        }
        s.remove_prefix(static_cast<std::size_t>(n));
    }
}

bool hasEvent(const pollfd &p, short ev)
{
    return (static_cast<unsigned>(p.revents) & static_cast<unsigned>(ev)) != 0U;
}

bool setNonBlockCloexec(int fd)
{
    const int fl = ::fcntl(fd, F_GETFL, 0);           // NOLINT(cppcoreguidelines-pro-type-vararg)
    const int fdfl = ::fcntl(fd, F_GETFD, 0);         // NOLINT(cppcoreguidelines-pro-type-vararg)
    return fl != -1 && fdfl != -1 &&
           ::fcntl(fd, F_SETFL, static_cast<int>(static_cast<unsigned>(fl) | static_cast<unsigned>(O_NONBLOCK))) == 0 && // NOLINT(cppcoreguidelines-pro-type-vararg)
           ::fcntl(fd, F_SETFD, static_cast<int>(static_cast<unsigned>(fdfl) | static_cast<unsigned>(FD_CLOEXEC))) == 0; // NOLINT(cppcoreguidelines-pro-type-vararg)
}

} // namespace

struct Terminal::Saved {
    termios tio{};
    bool    rawSet = false;
    std::array<struct sigaction, 4> oldActions{};
    bool    handlersSet = false;
    bool    mouse = false;
};

namespace {
constexpr std::array<int, 4> kSignals{SIGINT, SIGTERM, SIGHUP, SIGWINCH};
}

void Terminal::setMouse(bool on)
{
    if (m_saved->mouse == on)
        return;
    writeAll(STDOUT_FILENO, on ? kMouseOn : kMouseOff);
    m_saved->mouse = on;
}

std::expected<std::unique_ptr<Terminal>, std::string> Terminal::open(bool mouse)
{
    if (::isatty(STDIN_FILENO) != 1 || ::isatty(STDOUT_FILENO) != 1)
        return std::unexpected("the interactive mode needs a terminal on stdin and stdout");

    std::unique_ptr<Terminal> t(new Terminal());
    t->m_saved = std::make_unique<Saved>();
    Saved &s = *t->m_saved;

    if (::tcgetattr(STDIN_FILENO, &s.tio) != 0)
        return std::unexpected(std::format("can't read terminal settings: {}", std::strerror(errno))); // NOLINT(concurrency-mt-unsafe)
    termios raw = s.tio;
    raw.c_iflag &= ~static_cast<tcflag_t>(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_cflag |= static_cast<tcflag_t>(CS8);
    raw.c_lflag &= ~static_cast<tcflag_t>(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN] = 1;  // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    raw.c_cc[VTIME] = 0; // NOLINT(cppcoreguidelines-pro-bounds-constant-array-index)
    if (::tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0)
        return std::unexpected(std::format("can't set raw mode: {}", std::strerror(errno))); // NOLINT(concurrency-mt-unsafe)
    s.rawSet = true;

    if (g_sigPipe[0] < 0 &&
        (::pipe(g_sigPipe.data()) != 0 || !setNonBlockCloexec(g_sigPipe[0]) || !setNonBlockCloexec(g_sigPipe[1])))
        return std::unexpected("can't create the signal pipe");
    for (std::size_t i = 0; i < kSignals.size(); ++i) {
        struct sigaction sa{};
        sa.sa_handler = onSignal; // NOLINT(cppcoreguidelines-pro-type-union-access)
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = 0;
        ::sigaction(kSignals.at(i), &sa, &s.oldActions.at(i));
    }
    s.handlersSet = true;

    writeAll(STDOUT_FILENO, kEnter);
    if (mouse) {
        writeAll(STDOUT_FILENO, kMouseOn);
        s.mouse = true;
    }
    return t;
}

Terminal::~Terminal() { restore(); }

void Terminal::restore() noexcept
{
    if (!m_saved)
        return;
    Saved &s = *m_saved;
    if (s.mouse)
        writeAll(STDOUT_FILENO, kMouseOff);
    writeAll(STDOUT_FILENO, kLeave);
    if (s.rawSet)
        ::tcsetattr(STDIN_FILENO, TCSAFLUSH, &s.tio);
    if (s.handlersSet) {
        for (std::size_t i = 0; i < kSignals.size(); ++i)
            ::sigaction(kSignals.at(i), &s.oldActions.at(i), nullptr);
    }
    m_saved.reset();
}

Terminal::Size Terminal::size() const
{
    winsize ws{};
    if (::ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) // NOLINT(cppcoreguidelines-pro-type-vararg)
        return {.width = ws.ws_col, .height = ws.ws_row};
    return {};
}

void Terminal::write(std::string_view bytes) { writeAll(STDOUT_FILENO, bytes); }

Terminal::Event Terminal::wait(int timeoutMs, std::string &bytes)
{
    bytes.clear();
    std::array<pollfd, 2> fds{{{.fd = STDIN_FILENO, .events = POLLIN, .revents = 0},
                               {.fd = g_sigPipe[0], .events = POLLIN, .revents = 0}}};
    while (true) {
        const int n = ::poll(fds.data(), fds.size(), timeoutMs);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return Event::Closed;
        }
        if (n == 0)
            return Event::Timeout;
        break;
    }
    if (hasEvent(fds[1], POLLIN)) {
        unsigned char sig = 0;
        Event ev = Event::Timeout;
        while (::read(g_sigPipe[0], &sig, 1) == 1) {
            if (sig == SIGWINCH && ev != Event::Quit)
                ev = Event::Resize;
            else if (sig != SIGWINCH)
                ev = Event::Quit;
        }
        if (ev != Event::Timeout)
            return ev;
    }
    if (hasEvent(fds[0], POLLIN) || hasEvent(fds[0], POLLHUP) || hasEvent(fds[0], POLLERR)) {
        std::array<char, 512> buf{};
        const ssize_t n = ::read(STDIN_FILENO, buf.data(), buf.size());
        if (n > 0) {
            bytes.assign(buf.data(), static_cast<std::size_t>(n));
            return Event::Input;
        }
        if (n < 0 && (errno == EINTR || errno == EAGAIN))
            return Event::Timeout;
        return Event::Closed; // EOF: the terminal went away
    }
    return Event::Timeout;
}

std::string osc52(std::string_view text)
{
    static constexpr std::string_view kB64 =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out = "\x1b]52;c;";
    std::size_t i = 0;
    while (i + 3 <= text.size()) {
        const auto v = (static_cast<unsigned>(static_cast<unsigned char>(text[i])) << 16U) |
                       (static_cast<unsigned>(static_cast<unsigned char>(text[i + 1])) << 8U) |
                       static_cast<unsigned>(static_cast<unsigned char>(text[i + 2]));
        out += kB64[(v >> 18U) & 63U];
        out += kB64[(v >> 12U) & 63U];
        out += kB64[(v >> 6U) & 63U];
        out += kB64[v & 63U];
        i += 3;
    }
    const std::size_t rest = text.size() - i;
    if (rest > 0) {
        unsigned v = static_cast<unsigned>(static_cast<unsigned char>(text[i])) << 16U;
        if (rest == 2)
            v |= static_cast<unsigned>(static_cast<unsigned char>(text[i + 1])) << 8U;
        out += kB64[(v >> 18U) & 63U];
        out += kB64[(v >> 12U) & 63U];
        out += rest == 2 ? kB64[(v >> 6U) & 63U] : '=';
        out += '=';
    }
    out += '\x07';
    return out;
}

} // namespace ncc::term
