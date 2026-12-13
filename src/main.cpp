#include <exception>
#include <iostream>

int run_gui_app();

int main() {
    try {
        return run_gui_app();
    } catch (const std::exception& error) {
        std::cerr << "lab2_app: " << error.what() << '\n';
        return 1;
    }
}
