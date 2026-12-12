#pragma once

namespace httplib {
class Server;
}

namespace server {

void register_auth_routes(httplib::Server& http);

}
