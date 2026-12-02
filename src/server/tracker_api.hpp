#pragma once

namespace httplib {
class Server;
}

namespace server {

class Tracker;
void register_tracker_routes(httplib::Server& http, Tracker* tracker);

}
