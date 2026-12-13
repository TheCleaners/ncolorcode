// SPDX-License-Identifier: MIT
#pragma once

// The real terminal: raw mode, the alternate screen, size, input and
// signals. This is the only code that touches the tty; everything above it
// works on Keys and Grids. Covered by the pty smoke test, not unit tests.
//
// Signals use a self-pipe (as in qiftop): the handler only write()s the
// signal number, and wait() reports it as an event. SIGINT/SIGTERM/SIGHUP
// become Quit, SIGWINCH becomes Resize. With ISIG off, Ctrl-C arrives as a
// key, not a signal.

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>

namespace ncc::term {

class Terminal {
public:
    // Enter raw mode and the alternate screen on stdin/stdout; with `mouse`,
    // also turn on SGR mouse reporting (modes 1000 + 1006).
    [[nodiscard]] static std::expected<std::unique_ptr<Terminal>, std::string> open(bool mouse);

    // Turn mouse reporting on or off while open (restored on close either way).
    void setMouse(bool on);

    Terminal(const Terminal &) = delete;
    Terminal &operator=(const Terminal &) = delete;
    Terminal(Terminal &&) = delete;
    Terminal &operator=(Terminal &&) = delete;
    ~Terminal(); // restores everything, also on exceptions

    struct Size {
        int width = 80;
        int height = 24;
    };
    [[nodiscard]] Size size() const;

    void write(std::string_view bytes);

    enum class Event : std::uint8_t { Input, Resize, Quit, Timeout, Closed };

    // Wait up to `timeoutMs` (-1: forever) for input or a signal. On Input,
    // `bytes` holds what was read.
    [[nodiscard]] Event wait(int timeoutMs, std::string &bytes);

private:
    Terminal() = default;
    void restore() noexcept;

    struct Saved;
    std::unique_ptr<Saved> m_saved;
};

// OSC 52 "set clipboard" sequence for `text` (base64-encoded).
[[nodiscard]] std::string osc52(std::string_view text);

} // namespace ncc::term
