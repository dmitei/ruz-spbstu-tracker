#pragma once

namespace httplib {
class Server;
}

namespace server {

class Database;
class RuzClient;

void register_all_routes(httplib::Server& http, const RuzClient& ruz, const Database* database,
                         int demo_changes = 0);

}
