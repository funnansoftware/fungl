#include <SDL3/SDL_hints.h>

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

    [[nodiscard]] auto FileName(const std::filesystem::path& path) -> std::string
    {
        if (std::empty(path))
        {
            return "observations.txt";
        }

        const auto name = path.filename().u8string();
        return {std::begin(name), std::end(name)};
    }

    [[nodiscard]] auto NextFrame(const View& view, bool benchmark, std::string_view operation) -> std::optional<std::chrono::milliseconds>
    {
        // The timing label is ready only after display. Present it once even
        // when the caret is offscreen. Scripted frames always poll immediately.
        if (benchmark || !std::empty(operation))
        {
            return std::chrono::milliseconds::zero();
        }

        return view.waitTimeout(Clock::now());
    }

    struct Options
    {
        bool benchmark{};
        std::filesystem::path font;
        std::filesystem::path file;
    };

    [[nodiscard]] auto ParseOptions(auto args) -> std::optional<Options>
    {
        Options options;

        if (!std::empty(args) && std::filesystem::path{args.front()} == "--benchmark")
        {
            options.benchmark = true;
            args = args.subspan(1);
        }

        if (!std::empty(args) && std::filesystem::path{args.front()} == "--font")
        {
            if (std::size(args) < 2)
            {
                return std::nullopt;
            }

            options.font = args[1];
            args = args.subspan(2);
        }

        if (std::size(args) > 1)
        {
            return std::nullopt;
        }

        if (!std::empty(args))
        {
            options.file = args.front();
        }

        return options;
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
    const auto options = ParseOptions(args.subspan(1));

    if (!options)
    {
        std::cerr << "Usage: texteditor [--benchmark] [--font font.ttf] [file.txt]\n";
        return 1;
    }

    const auto& [benchmark, font, path] = *options;
    auto document = Load(path);

    if (!document)
    {
        std::cerr << document.error().message << '\n';
        return 1;
    }

    // Request inline composition before video initialization. The OS still owns the candidate list.
    std::ignore = SDL_SetHint(SDL_HINT_IME_IMPLEMENTED_UI, "composition");
    auto window = fungl::Window::create();

    if (!window)
    {
        std::cerr << window.error().message << '\n';
        return 1;
    }

    View view{FileName(path)};

    if (auto loaded = view.loadFont(font); !loaded)
    {
        std::cerr << loaded.error().message << '\n';
        return 1;
    }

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

    // Poll once to draw the initial frame and drain any startup input.
    std::optional<std::chrono::milliseconds> timeout{std::chrono::milliseconds::zero()};

    while (window->isOpen())
    {
        if (auto processed = window->waitEvents(timeout); !processed)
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
        const auto operation = Input::apply(*document, view, actions, paste);

        if (auto drawn = view.draw(*window, *document); !drawn)
        {
            std::cerr << drawn.error().message << '\n';
            return 1;
        }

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
        timeout = NextFrame(view, benchmark, operation);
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
