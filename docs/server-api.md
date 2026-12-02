# Запуск сервера и проверка API

Для сборки нужны CMake 3.26+, компилятор C++20, OpenSSL и библиотека PostgreSQL (`libpq-dev` в Ubuntu). На macOS с Homebrew можно передать CMake пути к библиотекам через `-DOPENSSL_ROOT_DIR="$(brew --prefix openssl@3)"` и `-DPostgreSQL_ROOT="$(brew --prefix postgresql@15)"`.

```bash
cmake -S . -B build/local -DCMAKE_BUILD_TYPE=Debug
cmake --build build/local --parallel
ctest --test-dir build/local --output-on-failure
```

Запустите сервер с адресом отдельной базы PostgreSQL. Сервер создаст в ней таблицы `tracker_*`. Адрес для примера ниже предполагает, что база `ruz_tracker` и пользователь `postgres` уже существуют.

```bash
DATABASE_URL='postgresql://postgres@localhost:5432/ruz_tracker' ./build/local/src/server/server
```

По умолчанию сервер слушает `127.0.0.1:8080`. Адрес и порт можно изменить через `SERVER_HOST` и `SERVER_PORT`. Без `DATABASE_URL` доступна выдача токена, а шесть маршрутов ниже возвращают `503`.

| Метод и путь | Параметры и результат |
|---|---|
| `GET /api/v1/groups/{id}/schedule` | Расписание группы. Необязательные `from` и `to` включительно, формат `YYYY-MM-DD`. |
| `GET /api/v1/teachers/{id}/schedule` | Расписание преподавателя с теми же параметрами. |
| `GET /api/v1/favorites` | Массив записей пользователя. |
| `POST /api/v1/favorites` | JSON с `type` (`group` или `teacher`) и `object_id` (ID в РУЗ). Ответ содержит созданную запись и её `id`. |
| `DELETE /api/v1/favorites/{id}` | Используйте `id` записи избранного из ответа, например `/api/v1/favorites/1`. |
| `GET /api/v1/changes` | Массив изменений по текущему избранному. Параметр `since` принимает дату в UTC или значение RFC 3339, например `2026-09-07T10:00:00Z`. |

Для избранного и истории передавайте `X-Username`. Это имя из контракта задания. Выданный существующему клиенту токен пока сохраняется локально и не используется для проверки личности.

```bash
curl 'http://127.0.0.1:8080/api/v1/groups/45429/schedule?from=2026-09-07&to=2026-09-13'
curl 'http://127.0.0.1:8080/api/v1/teachers/17505/schedule?from=2026-09-07&to=2026-09-13'
curl -H 'X-Username: student' -H 'Content-Type: application/json' \
  -d '{"type":"group","object_id":45429}' http://127.0.0.1:8080/api/v1/favorites
curl -H 'X-Username: student' http://127.0.0.1:8080/api/v1/favorites
curl -H 'X-Username: student' 'http://127.0.0.1:8080/api/v1/changes?since=2026-09-07'
```

Если даты не заданы, сервер выдаёт расписание текущей недели по времени Санкт-Петербурга. При заданном `from` без `to` период заканчивается в воскресенье той же недели. Один запрос охватывает до 31 дня.

`SCHEDULE_TTL_SECONDS` задаёт срок актуальности кэша, по умолчанию 300 секунд. `MONITOR_INTERVAL_SECONDS` задаёт интервал проверки расписаний избранного на текущую и следующую недели, по умолчанию 300 секунд. Значение `0` отключает фоновую проверку. `RUZ_ORIGIN` позволяет заменить адрес РУЗ для тестирования.
