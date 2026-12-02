<div align="center">
  <h1>ruz-spbstu-tracker</h1>
  <p><em>Конструирование ПО 2026, Курсовой проект</em></p>
</div>

<hr />
<h2>Введение</h2>

<p><strong>Состав группы:</strong></p>
<ol>
  <li>Иванова Ксения Дмитриевна, 5140904/40105</li>
  <li>Кижин Евгений Дмитриевич, 5140904/40105</li>
  <li>Шабалин Дмитрий Данилович, 5140904/40105</li>
  <li>Щадилов Арсений, 5140904/40105</li>
</ol>

<p><strong>Тема проекта:</strong> Сервис отслеживания изменений университетского расписания (<code>API ruz.spbstu.ru</code>) с возможностью добавления групп, преподавателей и занятий в избранное и получения уведомлений об изменениях.</p>

<p><strong>Технологический стек:</strong> язык C++ (стандарт C++20), TUI-клиент, система автоматизации сборки CMake, база данных PostgreSQL, запуск посредством Docker Compose.</p>

<p><strong>Репозиторий:</strong> <a href="https://github.com/qhmsux6h4d/ruz-spbstu-tracker">github.com/qhmsux6h4d/ruz-spbstu-tracker</a></p>

<hr />
<h2>Проблема</h2>

<p>Студентам и преподавателям сложно отслеживать изменения в электронном расписании <code>ruz.spbstu.ru</code> из-за отсутствия уведомлений о правках и функции избранного, позволяющей не вводить поисковый запрос каждый раз вручную. Пользователи вынуждены регулярно проверять расписание самостоятельно, что неудобно и увеличивает вероятность пропустить важные изменения.</p>

<hr />
<h2>Требования</h2>

<p><strong>Пользовательские сценарии:</strong></p>
<ol>
  <li>Выделять важные занятия, чтобы всегда быть в курсе актуальной информации и быстро находить нужные события в расписании.</li>
  <li>Добавлять учебную группу в избранное, чтобы быстро получать её расписание.</li>
  <li>Получать уведомления, когда в расписании избранной группы происходят изменения.</li>
</ol>

<p><strong>Оценка числа пользователей:</strong> 10 000 активных пользователей в сутки (нагрузка может быть неравномерной в зависимости от времени суток и других факторов).</p>
<p><strong>Период хранения информации:</strong> 5 лет.</p>

<hr />
<h2>Архитектура</h2>

<p><strong>Диаграмма системного контекста (C4)</strong></p>
<p align="center">
  <img src="docs/c4-1-context.png" alt="Диаграмма системного контекста (C4)" width="800" />
</p>

<p><strong>Диаграмма контейнеров (C4)</strong></p>
<p align="center">
  <img src="docs/c4-2-container.png" alt="Диаграмма контейнеров (C4)" width="800" />
</p>

<p><strong>Характер нагрузки на сервис:</strong></p>
<ul>
  <li><strong>R/W:</strong> основная нагрузка приходится на чтение (просмотр сохранённых данных), запись происходит при обновлении расписания и изменении пользовательских данных — грубо <strong>90% чтения и 10% записи</strong>.</li>
  <li><strong>RPS:</strong> при 10 000 DAU и 5 запросах от пользователя получается 50 000 запросов в сутки (<strong>0.58 RPS</strong> в среднем). При пиковом коэффициенте ×15 нагрузка достигает <strong>8.7 RPS</strong>.</li>
  <li><strong>Трафик:</strong> при среднем размере запроса/ответа в 20 КБ суточный трафик между клиентом и сервером составит около <strong>1 ГБ</strong>, а на пике — <strong>174 КБ/с</strong>. Трафик между сервером и внешним API расписания зависит от числа отслеживаемых групп и частоты опроса монитора изменений.</li>
  <li><strong>Хранилище:</strong> основной объём занимают расписания, история изменений, профили пользователей, избранное и уведомления. Архитектура БД должна предусматривать масштабирование дискового пространства без изменения схемы.</li>
</ul>

<p><strong>Контракты API.</strong> Взаимодействие клиента с сервером осуществляется по протоколу HTTP в формате JSON (REST API): </p>
<div align="center">
<table>
  <thead>
    <tr>
      <th>Метод</th>
      <th>Endpoint</th>
      <th>Назначение</th>
    </tr>
  </thead>
  <tbody>
    <tr>
      <td><code>GET</code></td>
      <td><code>/api/v1/groups/{id}/schedule</code></td>
      <td>Получение расписания группы</td>
    </tr>
    <tr>
      <td><code>GET</code></td>
      <td><code>/api/v1/teachers/{id}/schedule</code></td>
      <td>Получение расписания преподавателя</td>
    </tr>
    <tr>
      <td><code>GET</code></td>
      <td><code>/api/v1/favorites</code></td>
      <td>Получение списка избранного</td>
    </tr>
    <tr>
      <td><code>POST</code></td>
      <td><code>/api/v1/favorites</code></td>
      <td>Добавление объекта в избранное</td>
    </tr>
    <tr>
      <td><code>DELETE</code></td>
      <td><code>/api/v1/favorites/{id}</code></td>
      <td>Удаление объекта из избранного</td>
    </tr>
    <tr>
      <td><code>GET</code></td>
      <td><code>/api/v1/changes</code></td>
      <td>Получение обнаруженных изменений</td>
    </tr>
  </tbody>
</table>
</div>

<p><strong>Query-параметры:</strong> <code>from</code> и <code>to</code> для фильтрации по диапазону времени; <code>since</code> для получения изменений начиная с определённой метки времени.</p>
<p><strong>Коды ответа:</strong> <code>200</code> / <code>201</code> — успех, <code>400</code> — некорректные параметры, <code>404</code> — объект не найден, <code>500</code> — внутренняя ошибка сервера.</p>

<p><strong>Нефункциональные требования:</strong></p>

<div align="center">
<table>
  <thead>
    <tr>
      <th>Операция</th>
      <th>Ожидаемое время отклика</th>
    </tr>
  </thead>
  <tbody>
    <tr>
      <td>Получение расписания из БД</td>
      <td>до 300 мс</td>
    </tr>
    <tr>
      <td>Получение списка избранного</td>
      <td>до 300 мс</td>
    </tr>
    <tr>
      <td>Получение истории изменений</td>
      <td>до 300 мс</td>
    </tr>
    <tr>
      <td>Добавление или удаление избранного</td>
      <td>до 300 мс</td>
    </tr>
    <tr>
      <td>Первичное получение расписания из внешнего API</td>
      <td>до 3 секунд</td>
    </tr>
  </tbody>
</table>
</div>

<p><strong>Структура базы данных:</strong></p>

<div align="center">
<table>
  <thead>
    <tr>
      <th>Таблица</th>
      <th>Описание</th>
      <th>Поля</th>
    </tr>
  </thead>
  <tbody>
    <tr>
      <td><code>users</code></td>
      <td>Пользователи сервиса</td>
      <td><code>id</code> (PK), <code>username</code>, <code>created_at</code></td>
    </tr>
    <tr>
      <td><code>groups</code></td>
      <td>Учебные группы</td>
      <td><code>id</code> (PK), <code>name</code></td>
    </tr>
    <tr>
      <td><code>teachers</code></td>
      <td>Преподаватели</td>
      <td><code>id</code> (PK), <code>name</code></td>
    </tr>
    <tr>
      <td><code>favorites</code></td>
      <td>Избранные объекты пользователей</td>
      <td><code>id</code> (PK), <code>user_id</code> (FK), <code>group_id</code> (FK, nullable), <code>teacher_id</code> (FK, nullable), <code>created_at</code></td>
    </tr>
    <tr>
      <td><code>lessons</code></td>
      <td>Актуальные занятия в расписании</td>
      <td><code>id</code> (PK), <code>group_id</code> (FK), <code>teacher_id</code> (FK), <code>name</code>, <code>start_time</code>, <code>end_time</code>, <code>location</code></td>
    </tr>
    <tr>
      <td><code>changes</code></td>
      <td>История обнаруженных изменений</td>
      <td><code>id</code> (PK), <code>lesson_id</code> (FK), <code>change_type</code>, <code>old_data</code>, <code>new_data</code>, <code>detected_at</code></td>
    </tr>
    <tr>
      <td><code>notifications</code></td>
      <td>Уведомления для пользователей</td>
      <td><code>id</code> (PK), <code>user_id</code> (FK), <code>change_id</code> (FK), <code>created_at</code>, <code>is_read</code></td>
    </tr>
  </tbody>
</table>
</div>

<p>Схема БД и обоснование соответствия нефункциональным требованиям</p>
<p>Схема масштабирования сервиса при росте нагрузки в 10 раз</]>

## Локальный запуск и получение токена

Для сборки нужны CMake 3.26+, компилятор с поддержкой C++20 и OpenSSL.
При первом запуске CMake скачает зависимости проекта.

```bash
cmake -S . -B build/local -DCMAKE_BUILD_TYPE=Debug
cmake --build build/local --parallel
ctest --test-dir build/local --output-on-failure
```

Запустите сервер в первом терминале.

```bash
./build/local/src/server/server
```

Во втором терминале запустите клиент. Для проверки с чистым хранилищем
на macOS или Linux можно задать временный каталог.

```bash
export XDG_CONFIG_HOME="$(mktemp -d)"
./build/local/src/client/client --username student
```

При первом запуске клиент отправит `POST /api/v1/auth/token` с JSON
`{"username":"student"}`. Сервер вернёт статус 201 и JSON с полем `token`.
Клиент сохранит токен в `$XDG_CONFIG_HOME/ruz-spbstu-tracker/token`. Выйдите
из клиента клавишей `q` и повторите ту же команду запуска в этом терминале.
Клиент подхватит токен из файла. Без `XDG_CONFIG_HOME` на macOS и Linux
используется `~/.config/ruz-spbstu-tracker/token`.

Сервер слушает `127.0.0.1:8080`. Этот этап реализует выдачу токена по имени
пользователя и его локальное сохранение в клиенте. PostgreSQL для запуска
не требуется. Проверка личности и использование токена в защищённых
запросах относятся к следующим этапам.
