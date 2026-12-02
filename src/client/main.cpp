#include "config/client_config.hpp"
#include "storage/file_token_storage.hpp"
#include "network/http_api_client.hpp"
#include "network/async_api_client.hpp"
#include "app/client_controller.hpp"
#include "ui/tui_view.hpp"

#include <iostream>
#include <memory>

int main(int argc, char* argv[]) {
    try {
        auto config = client::ClientConfig::parse(argc, argv);
        if (config.show_help) {
            client::ClientConfig::print_help(std::cout);
            return 0;
        }

        auto storage = std::make_shared<client::FileTokenStorage>();
        auto http_client = std::make_shared<client::HttpApiClient>(config.host, config.port);
        auto async_client = std::make_shared<client::AsyncApiClient>(http_client);

        auto controller = std::make_shared<client::ClientController>(
            config, storage, async_client
        );

        client::TuiView view(controller);
        view.run();

        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Не удалось запустить клиент: " << ex.what() << "\n";
        return 1;
    }
}