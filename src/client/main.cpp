#include <client/app/client_controller.hpp>
#include <client/config/client_config.hpp>
#include <client/network/async_api_client.hpp>
#include <client/network/http_api_client.hpp>
#include <client/storage/file_token_storage.hpp>
#include <client/ui/tui_view.hpp>

#include <iostream>
#include <memory>

int main(int argc, char* argv[]) {
  try {
    auto config = client::ClientConfig::parse(argc, argv);
    if (config.show_help) {
      client::ClientConfig::print_help(std::cout);
      return 0;
    }

    auto token_storage = std::make_shared<client::FileTokenStorage>();
    auto http_client = std::make_shared<client::HttpApiClient>(config.host, config.port);
    auto async_client = std::make_shared<client::AsyncApiClient>(http_client);

    auto controller = std::make_shared<client::ClientController>(
        config, token_storage, async_client);

    client::TuiView view(controller);
    view.run();

    return 0;
  } catch (const std::exception& ex) {
    std::cerr << "Fatal error: " << ex.what() << "\n";
    return 1;
  }
}