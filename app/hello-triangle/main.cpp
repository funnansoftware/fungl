import std;
import fungl;

auto main() -> int
try
{
    fungl::Window window;
    (void)window;
    return 0;
}
catch (const std::exception& e)
{
    std::cerr << "Exception: " << e.what() << std::endl;
    return 1;
}