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
                           stations[i % std::size(stations)], notes[i % std::size(notes)]);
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

    [[nodiscard]] auto Key(Document& document, View& view, const fungl::EventKeyboard& key, std::string_view paste) -> std::string_view
    {
        using Keys = fungl::EventKeyboard::Key;
        using enum fungl::EventKeyboard::Modifiers;
        const auto [row, column] = document.caret();
        const bool shortcut = key.modifiers.test({Control, Super}, fungl::FlagMatch::Any);
        constexpr auto end = std::string_view::npos;

        switch (key.key)
        {
            case Keys::Backspace:
                document.backspace();
                return "Backspace";
            case Keys::Delete:
                document.erase();
                return "Delete";
            case Keys::Enter:
            case Keys::NumpadEnter:
                document.insert("\n");
                return "New line";
            case Keys::Tab:
                document.insert("\t");
                return "Tab";
            case Keys::F2:
                if (key.repeat)
                {
                    return {};
                }

                document.insert(paste);
                return "Paste 1k";
            case Keys::Left:
                document.left();
                break;
            case Keys::Right:
                document.right();
                break;
            case Keys::Up:
                document.moveTo({.row = row == 0 ? 0 : row - 1, .column = column});
                break;
            case Keys::Down:
                document.moveTo({.row = row + 1, .column = column});
                break;
            case Keys::PageUp:
            case Keys::PageDown:
                view.movePage(document, key.key == Keys::PageDown);
                break;
            case Keys::Home:
                document.moveTo({.row = shortcut ? 0 : row, .column = 0});
                break;
            case Keys::End:
                document.moveTo({.row = shortcut ? end : row, .column = end});
                break;
            default:
                return {};
        }

        return "Move";
    }

    // The input adapter passes on wheel motion, left presses and drags.
    [[nodiscard]] auto Mouse(Document& document, View& view, const fungl::EventMouse& mouse) -> std::string_view
    {
        if (mouse.type == fungl::EventMouse::Type::WheelScrolled)
        {
            // Positive wheel motion is up, toward the first line.
            view.scroll(document, -mouse.delta.y * WheelLines);
            return "Scroll";
        }

        if (mouse.type == fungl::EventMouse::Type::ButtonPressed)
        {
            view.press(document, mouse.position);
            return "Click";
        }

        return view.drag(document, mouse.position.y) ? "Scroll" : "";
    }

    [[nodiscard]] auto Apply(Document& document, View& view, const Input::Action& action, std::string_view paste) -> std::string_view
    {
        if (const auto* mouse = std::get_if<fungl::EventMouse>(&action))
        {
            return Mouse(document, view, *mouse);
        }

        if (std::holds_alternative<Input::Release>(action))
        {
            view.release();
            return {};
        }

        std::string_view operation;

        if (const auto* key = std::get_if<fungl::EventKeyboard>(&action))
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

    [[nodiscard]] auto FileName(const std::filesystem::path& path) -> std::string
    {
        if (std::empty(path))
        {
            return "observations.txt";
        }

        const auto name = path.filename().u8string();
        return {std::begin(name), std::end(name)};
    }

    // Report the last action that edited the document or moved the view.
    [[nodiscard]] auto ApplyAll(Document& document, View& view, std::span<const Input::Action> actions, std::string_view paste) -> std::string_view
    {
        std::string_view operation;

        for (const auto& action : actions)
        {
            const auto name = Apply(document, view, action, paste);

            if (!std::empty(name))
            {
                operation = name;
            }
        }

        return operation;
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
    const bool benchmark = argc > 1 && std::filesystem::path{args[1]} == "--benchmark";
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

    View view{FileName(path)};
    Input input;

    // A live resize can pause the main loop. Leave edits and benchmark steps for the next poll.
    const auto redraw = [&] { return view.redraw(*window, *document); };

    if (auto started = input.start(*window, redraw); !started)
    {
        std::cerr << started.error().message << '\n';
        return 1;
    }

    auto paste = Observations(PasteLines);
    std::string alternate;
    Benchmark run;

    if (benchmark)
    {
        alternate = Observations(PasteLines, PasteLines);
        document->moveTo({.row = document->lineCount() / 2, .column = 0});
        std::cout << std::format("Text Editor | {} initial lines | median / p95 per frame\n", document->lineCount());
    }

    while (window->isOpen())
    {
        if (auto processed = window->processEvents(); !processed)
        {
            std::cerr << processed.error().message << '\n';
            return 1;
        }

        if (!window->isOpen())
        {
            break;
        }

        if (auto resized = view.resize(*window, *document); !resized)
        {
            std::cerr << resized.error().message << '\n';
            return 1;
        }

        auto actions = input.take(*window);

        if (benchmark)
        {
            run.script(actions);
            // Identical pastes would leave the same text in the visible rows.
            paste.swap(alternate);
        }

        const auto start = Clock::now();
        const auto operation = ApplyAll(*document, view, actions, paste);
        view.draw(*window, *document);
        const double cpu = Milliseconds{Clock::now() - start}.count();

        if (auto displayed = window->display(); !displayed)
        {
            std::cerr << displayed.error().message << '\n';
            return 1;
        }

        const double elapsed = Milliseconds{Clock::now() - start}.count();

        if (benchmark && run.record(operation, {.cpu = cpu, .elapsed = elapsed}))
        {
            return 0;
        }

        view.report(operation, cpu, elapsed);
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
