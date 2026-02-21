#define CPPHTTPLIB_NO_EXCEPTIONS
#undef CPPHTTPLIB_OPENSSL_SUPPORT

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wfloat-equal"
#pragma GCC diagnostic ignored "-Wswitch-enum"
#endif

#include "../melatonin/httplib.h"

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif
#include <iostream>
#include <string>

int main()
{
    httplib::Client cli("localhost", 8080);
    
    std::cout << "Starting E2E Tests. Connecting to localhost:8080..." << std::endl;

    // 1. Check tools/list
    std::cout << "Testing tools/list endpoint..." << std::endl;
    std::string listPayload = "{\"jsonrpc\": \"2.0\", \"method\": \"tools/list\", \"params\": {}, \"id\": 1}";
    if (auto res = cli.Post("/mcp", listPayload, "application/json")) {
        if (res->status != 200 || res->body.find("get_component_tree") == std::string::npos) {
            std::cerr << "Failed tools/list. Status: " << res->status << " Body: " << res->body << std::endl;
            return 1;
        }
    } else {
        std::cerr << "HTTP Connection failed. Is mcp-test-app running?" << std::endl;
        return 1;
    }

    // 2. Check get_component_tree
    std::cout << "Testing get_component_tree tool..." << std::endl;
    std::string treePayload = "{\"jsonrpc\": \"2.0\", \"method\": \"tools/call\", \"params\": {\"name\": \"get_component_tree\", \"arguments\": {}}, \"id\": 2}";
    if (auto res = cli.Post("/mcp", treePayload, "application/json")) {
        if (res->body.find("test_button") == std::string::npos || res->body.find("test_slider") == std::string::npos) {
            std::cerr << "Tree did not contain test components: " << res->body << std::endl;
            return 1;
        }
    } else {
        std::cerr << "get_component_tree request failed." << std::endl;
        return 1;
    }

    // 3. Test click_component
    std::cout << "Testing click_component tool..." << std::endl;
    std::string clickPayload = "{\"jsonrpc\": \"2.0\", \"method\": \"tools/call\", \"params\": {\"name\": \"click_component\", \"arguments\": {\"targetId\": \"test_button\"}}, \"id\": 3}";
    if (auto res = cli.Post("/mcp", clickPayload, "application/json")) {
        if (res->body.find("Clicked test_button") == std::string::npos) {
            std::cerr << "Click tool failed: " << res->body << std::endl;
            return 1;
        }
    } else {
        std::cerr << "click_component request failed." << std::endl;
        return 1;
    }

    std::cout << "All E2E checks passed!" << std::endl;
    return 0;
}
