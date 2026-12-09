# Server setup and API

Build requirements are CMake 3.26+, a C++20 compiler, OpenSSL, and PostgreSQL client development files (`libpq-dev` on Ubuntu).

```bash
cmake -S . -B build/local -DCMAKE_BUILD_TYPE=Debug
cmake --build build/local --parallel
```

Start the server with a PostgreSQL connection string. It creates the required `tracker_*` tables. This example assumes that the `ruz_tracker` database and `postgres` user already exist.

```bash
DATABASE_URL='postgresql://postgres@localhost:5432/ruz_tracker' ./build/local/src/server/server --port 8080
```

By default, the server listens on all network interfaces at port `8080`. Override the address and port with `--host` and `--port`, or set `SERVER_HOST` and `SERVER_PORT`. Without `DATABASE_URL`, token issuance remains available while the six database-backed endpoints return `503`.

| Method and path | Parameters and result |
|---|---|
| `GET /api/v1/groups/{id}/schedule` | Group schedule. Optional inclusive `from` and `to` dates in `YYYY-MM-DD` format. |
| `GET /api/v1/teachers/{id}/schedule` | Teacher schedule with the same date parameters. |
| `GET /api/v1/favorites` | Returns the current user's favorites. |
| `POST /api/v1/favorites` | JSON body with `type` (`group` or `teacher`) and `object_id` (ID in RUZ). Returns the created favorite including its `id`. |
| `DELETE /api/v1/favorites/{id}` | Delete a favorite by the `id` returned when it was created. |
| `GET /api/v1/changes` | Changes for the current user's favorites. Optional `since` date in UTC or RFC 3339 timestamp. |

Pass the `X-Username` header when using favorites and change history. The token currently issued to the existing client is stored locally and is not used to authenticate these endpoints.

```bash
curl 'http://127.0.0.1:8080/api/v1/groups/45429/schedule?from=2026-09-07&to=2026-09-13'
curl 'http://127.0.0.1:8080/api/v1/teachers/17505/schedule?from=2026-09-07&to=2026-09-13'
curl -H 'X-Username: student' -H 'Content-Type: application/json' \
  -d '{"type":"group","object_id":45429}' http://127.0.0.1:8080/api/v1/favorites
curl -H 'X-Username: student' http://127.0.0.1:8080/api/v1/favorites
curl -H 'X-Username: student' 'http://127.0.0.1:8080/api/v1/changes?since=2026-09-07'
```

If dates are omitted, the server returns the current week in Saint Petersburg time. If `from` is set and `to` is omitted, the range ends on Sunday of that week. A request can cover up to 31 days.

`SCHEDULE_TTL_SECONDS` sets the cache lifetime in seconds (default: 300). `MONITOR_INTERVAL_SECONDS` sets how often favorites are refreshed for the current and next week (default: 300). Set it to `0` to disable background refresh. `RUZ_ORIGIN` overrides the RUZ API origin.
