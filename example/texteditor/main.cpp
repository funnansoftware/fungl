#include "Input.h"

import std;
import fungl;

#include "Benchmark.h"
#include "Document.h"
#include "View.h"

namespace
{
    using Clock = std::chrono::steady_clock;
    using Milliseconds = std::chrono::duration<double, std::milli>;
    constexpr float WheelLines = 3;
    constexpr std::size_t SampleLines = 100'000;
    constexpr std::size_t PasteLines = 1'000;

    [[nodiscard]] auto Observations(std::size_t count, std::size_t first = 0) -> std::string
    {
        constexpr std::array stations{"Juniper", "West Ridge", "Fox Hollow", "Lighthouse", "Pine Point"};
        constexpr std::array notes{"Thin clouds above the ridge.",      "Clear skies to the north.", "Faint radio signal.",
                                   "Light rain on the antenna.",        "Wind shifting east.",       "Fog lifting over the water.",
                                   "A flock of geese passing overhead."};
        constexpr std::size_t hours = 24;
        std::string text;

        for (std::size_t i = first; i < first + count; ++i)
        {
            std::format_to(std::back_inserter(text), "Day {:04}   {:02}:00   {:12}   {}\n", (i / hours) + 1, i % hours,
                           stations.at(i % std::size(stations)), notes.at(i % std::size(notes)));
        }

        return text;
    }

    [[nodiscard]] auto Load(const std::filesystem::path& path) -> std::expected<Document, fungl::Error>
    {
        if (std::empty(path))
        {
            auto sample = Observations(SampleLines);
            sample.pop_back();
            return Document{sample};
        }

        std::ifstream file{path, std::ios::binary | std::ios::ate};
        const auto bytes = file.tellg();
        std::string text;

        if (bytes < 0 || static_cast<std::uintmax_t>(bytes) > text.max_size())
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::WindowOperationFailed, .message = "Cannot open the input file"}};
        }

        text.resize(static_cast<std::size_t>(bytes));

        if (!file.seekg(0).read(std::data(text), bytes))
        {
            return std::unexpected{fungl::Error{.code = fungl::ErrorCode::WindowOperationFailed, .message = "Cannot read the input file"}};
        }

        constexpr std::string_view bom = "\xEF\xBB\xBF";
        return Document{std::string_view{text}.substr(text.starts_with(bom) ? std::size(bom) : 0)};
    }

    [[nodiscard]] auto Key(Document& document, View& view, const SDL_KeyboardEvent& key, std::string_view paste) -> std::string_view
    {
        const auto [row, column] = document.caret();
        const bool shortcut = (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
        constexpr auto end = std::string_view::npos;

        switch (key.key)
        {
            case SDLK_BACKSPACE:
                document.backspace();
                return "Backspace";
            case SDLK_DELETE:
                document.erase();
                return "Delete";
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                document.insert("\n");
                return "New line";
            case SDLK_TAB:
                document.insert("\t");
                return "Tab";
            case SDLK_F2:
                if (key.repeat)
                {
                    return {};
                }

                document.insert(paste);
                return "Paste 1k";
            case SDLK_LEFT:
                document.left();
                break;
            case SDLK_RIGHT:
                document.right();
                break;
            case SDLK_UP:
                document.moveTo({.row = row == 0 ? 0 : row - 1, .column = column});
                break;
            case SDLK_DOWN:
                document.moveTo({.row = row + 1, .column = column});
                break;
            case SDLK_PAGEUP:
            case SDLK_PAGEDOWN:
                view.movePage(document, key.key == SDLK_PAGEDOWN);
                break;
            case SDLK_HOME:
                document.moveTo({.row = shortcut ? 0 : row, .column = 0});
                break;
            case SDLK_END:
                document.moveTo({.row = shortcut ? end : row, .column = end});
                break;
            default:
                return {};
        }

        return "Move";
    }

    [[nodiscard]] auto Apply(Document& document, View& view, const Input::Action& action, std::string_view paste) -> std::string_view
    {
        if (const auto* wheel = std::get_if<SDL_MouseWheelEvent>(&action))
        {
            const auto direction = wheel->direction == SDL_MOUSEWHEEL_FLIPPED ? 1.0F : -1.0F;
            view.scroll(document, direction * wheel->y * WheelLines);
            return "Scroll";
        }

        if (const auto* button = std::get_if<SDL_MouseButtonEvent>(&action))
        {
            view.press(document, {.x = button->x, .y = button->y});
            return "Click";
        }

        if (const auto* motion = std::get_if<SDL_MouseMotionEvent>(&action))
        {
            return view.drag(document, motion->y) ? "Scroll" : "";
        }

        if (std::holds_alternative<Input::Release>(action))
        {
            view.release();
            return {};
        }

        std::string_view operation;

        if (const auto* key = std::get_if<SDL_KeyboardEvent>(&action))
        {
            operation = Key(document, view, *key, paste);
        }
        else if (const auto* typed = std::get_if<std::string>(&action))
        {
            document.insert(*typed);
            operation = "Type";
        }
        else if (const auto* clipboard = std::get_if<Input::Paste>(&action))
        {
            document.insert(clipboard->text);
            operation = "Paste";
        }

        if (!std::empty(operation))
        {
            view.reveal(document);
        }

        return operation;
    }

    [[nodiscard]] auto Run(fungl::Window& window, Document& document, View& view, bool benchmark) -> std::expected<void, fungl::Error>
    {
        Input input;

        if (auto started = input.start(); !started)
        {
            return started;
        }

        auto paste = Observations(PasteLines);
        std::string alternate;
        std::string timing = "Type, paste or scroll to measure";
        auto sampleStart = Clock::now();
        int frames{};
        int fps{};
        Benchmark run;

        if (benchmark)
        {
            alternate = Observations(PasteLines, PasteLines);
            document.moveTo({.row = document.lineCount() / 2, .column = 0});
            std::cout << std::format("Text Editor | {} initial lines | median / p95 per frame\n", document.lineCount());
        }

        while (window.isOpen())
        {
            if (auto processed = window.processEvents(); !processed)
            {
                return processed;
            }

            if (!window.isOpen())
            {
                break;
            }

            const auto size = window.size();

            if (!size)
            {
                return std::unexpected{size.error()};
            }

            view.resize(*size, document);
            auto actions = input.take();

            if (benchmark)
            {
                run.script(actions);
                // Identical pastes would leave the same text in the visible rows.
                paste.swap(alternate);
            }

            std::string_view operation;
            const auto start = Clock::now();

            for (const auto& action : actions)
            {
                const auto name = Apply(document, view, action, paste);

                if (!std::empty(name))
                {
                    operation = name;
                }
            }

            view.draw(window, document, timing, fps);
            const double cpu = Milliseconds{Clock::now() - start}.count();

            if (auto displayed = window.display(); !displayed)
            {
                return displayed;
            }

            const auto end = Clock::now();
            const double elapsed = Milliseconds{end - start}.count();

            if (benchmark && run.record(operation, {.cpu = cpu, .elapsed = elapsed}))
            {
                return {};
            }

            if (!std::empty(operation))
            {
                timing = std::format("{}   {:.3f} ms CPU   {:.2f} ms incl. display", operation, cpu, elapsed);
            }

            ++frames;
            constexpr double interval = 0.5;
            const double seconds = std::chrono::duration<double>{end - sampleStart}.count();

            if (seconds >= interval)
            {
                fps = static_cast<int>(std::lround(frames / seconds));
                frames = 0;
                sampleStart = end;
            }
        }

        return {};
    }
}

#ifdef _MSC_VER
auto wmain(int argc, wchar_t* argv[]) -> int
#else
auto main(int argc, char* argv[]) -> int
#endif
try
{
    const std::span args{argv, static_cast<std::size_t>(argc)};
    const bool benchmark = argc > 1 && std::filesystem::path{args.subspan(1).front()} == "--benchmark";
    const int first = benchmark ? 2 : 1;

    if (argc > first + 1)
    {
        std::cerr << "Usage: texteditor [--benchmark] [file.txt]\n";
        return 1;
    }

    const auto path = argc > first ? std::filesystem::path{args.back()} : std::filesystem::path{};
    auto document = Load(path);

    if (!document)
    {
        std::cerr << document.error().message << '\n';
        return 1;
    }

    auto window = fungl::Window::create();

    if (!window)
    {
        std::cerr << window.error().message << '\n';
        return 1;
    }

    const auto name = path.filename().u8string();
    View view{std::empty(path) ? "observations.txt" : std::string{std::begin(name), std::end(name)}};

    if (auto result = Run(*window, *document, view, benchmark); !result)
    {
        std::cerr << result.error().message << '\n';
        return 1;
    }

    return 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
catch (...)
{
    std::cerr << "Unexpected error in Text Editor\n";
    return 1;
}
