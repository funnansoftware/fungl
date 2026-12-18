#include <chrono>
#include <thread>
import std;
import fungl;

auto main() -> int
try
{
    fungl::Window window;
    window.handleEvent(
        [&window](const fungl::EventWindow& e)
        {
            if (e.type == fungl::EventWindow::Type::Closed)
            {
                window.close();
            }
        });

    while (window.isOpen())
    {
        window.processEvents();
        // window.draw(shape(s));
        // window.display();
    }

    return 0;
}
catch (const std::exception& e)
{
    std::cerr << "Exception: " << e.what() << std::endl;
    return 1;
}