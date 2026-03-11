#include <exception>
#include <iostream>

void run_world_systems_tests();
void run_protocol_tests();
void run_display_socket_policy_tests();
void run_redis_store_integration_tests();

int main() {
    try {
        run_world_systems_tests();
        run_protocol_tests();
        run_display_socket_policy_tests();
        run_redis_store_integration_tests();
        std::cout << "All game_server tests passed" << std::endl;
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Test failure: " << ex.what() << std::endl;
        return 1;
    }
}
