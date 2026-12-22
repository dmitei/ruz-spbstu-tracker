#pragma once

namespace server {

// Executed under the schema advisory lock in a single transaction.
inline constexpr char schema[] = R"sql(
DO $schema$
BEGIN
    IF to_regclass('server_users') IS NOT NULL THEN
        ALTER TABLE server_users RENAME TO users;
        UPDATE users SET token = encode(sha256(convert_to(token, 'UTF8')), 'hex');
        ALTER TABLE users ADD CHECK (length(trim(name)) > 0), ADD CHECK (length(token) > 0);
    ELSIF EXISTS (SELECT FROM information_schema.columns WHERE table_schema = current_schema()
                  AND table_name = 'users' AND column_name = 'token_hash') THEN
        -- The previous monitor build already hashed tokens.
        ALTER TABLE users RENAME COLUMN token_hash TO token;
        DROP VIEW favourite_targets;
        ALTER TABLE faculties ALTER COLUMN ruz_id TYPE integer;
        ALTER TABLE groups ALTER COLUMN ruz_id TYPE integer;
        ALTER TABLE professors ALTER COLUMN ruz_id TYPE integer;
        DROP INDEX favourites_user_group_uq, favourites_user_professor_uq;
        ALTER TABLE favourites ALTER COLUMN name DROP NOT NULL;
        UPDATE professors SET data = (data - 'oid') || jsonb_build_object('ruz_oid', data->'oid')
            WHERE data ? 'oid';
    END IF;
    CREATE TABLE IF NOT EXISTS users (
        id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
        name text NOT NULL UNIQUE CHECK (length(trim(name)) > 0),
        token text NOT NULL UNIQUE CHECK (length(token) > 0)
    );
    CREATE TABLE IF NOT EXISTS faculties (
        id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
        ruz_id integer NOT NULL UNIQUE,
        name text, abbr text,
        position integer
    );
    CREATE TABLE IF NOT EXISTS groups (
        id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
        faculty_id bigint NOT NULL REFERENCES faculties(id),
        ruz_id integer NOT NULL UNIQUE,
        data jsonb NOT NULL,
        position integer
    );
    CREATE TABLE IF NOT EXISTS professors (
        id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
        ruz_id integer NOT NULL UNIQUE,
        data jsonb NOT NULL,
        position integer
    );
    CREATE TABLE IF NOT EXISTS catalogue_updates (
        kind text PRIMARY KEY,
        updated_at timestamptz NOT NULL
    );

    -- Legacy favourites and individual lookups may precede the first catalogue refresh.
    INSERT INTO faculties (ruz_id) VALUES (0) ON CONFLICT DO NOTHING;
    IF to_regclass('server_favorites') IS NOT NULL THEN
        INSERT INTO groups (faculty_id, ruz_id, data)
            SELECT (SELECT id FROM faculties WHERE ruz_id = 0), object_id,
                   jsonb_build_object('id', object_id, 'name', name)
            FROM server_favorites WHERE type = 'group' ORDER BY id DESC
            ON CONFLICT DO NOTHING;
        INSERT INTO professors (ruz_id, data)
            SELECT object_id, jsonb_build_object('id', object_id, 'full_name', name)
            FROM server_favorites WHERE type = 'teacher' ORDER BY id DESC
            ON CONFLICT DO NOTHING;
        ALTER TABLE server_favorites RENAME TO favourites;
        ALTER TABLE favourites
            ADD COLUMN group_id bigint REFERENCES groups(id),
            ADD COLUMN professor_id bigint REFERENCES professors(id);
        UPDATE favourites f SET group_id = g.id FROM groups g
            WHERE f.type = 'group' AND f.object_id = g.ruz_id;
        UPDATE favourites f SET professor_id = p.id FROM professors p
            WHERE f.type = 'teacher' AND f.object_id = p.ruz_id;
        ALTER TABLE favourites ADD CHECK (num_nulls(group_id, professor_id) = 1);
        ALTER TABLE favourites DROP COLUMN type, DROP COLUMN object_id, ALTER COLUMN name DROP NOT NULL;
    END IF;
    CREATE TABLE IF NOT EXISTS favourites (
        id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
        user_id bigint NOT NULL REFERENCES users(id) ON DELETE CASCADE,
        name text,
        group_id bigint REFERENCES groups(id),
        professor_id bigint REFERENCES professors(id),
        CHECK (num_nulls(group_id, professor_id) = 1)
    );
    CREATE UNIQUE INDEX IF NOT EXISTS favourites_user_group_uq
        ON favourites(user_id, group_id) WHERE group_id IS NOT NULL;
    CREATE UNIQUE INDEX IF NOT EXISTS favourites_user_professor_uq
        ON favourites(user_id, professor_id) WHERE professor_id IS NOT NULL;
    CREATE INDEX IF NOT EXISTS favourites_user_idx ON favourites(user_id, id);

    CREATE OR REPLACE VIEW favourite_targets AS
        SELECT f.id, f.user_id, f.group_id, f.professor_id,
               coalesce(f.name, g.data->>'name', p.data->>'full_name') AS name,
               CASE WHEN f.group_id IS NULL THEN 'teacher' ELSE 'group' END AS type,
               coalesce(g.ruz_id, p.ruz_id) AS object_id
        FROM favourites f LEFT JOIN groups g ON g.id = f.group_id
        LEFT JOIN professors p ON p.id = f.professor_id;

    -- Each object has one live row per week. Keep older payloads with their original IDs.
    CREATE TABLE IF NOT EXISTS schedule_history (
        id bigint PRIMARY KEY,
        payload jsonb NOT NULL,
        days_hash text NOT NULL,
        updated_at timestamptz NOT NULL
    );
    CREATE TABLE IF NOT EXISTS notification_history (
        id bigint PRIMARY KEY,
        user_id bigint NOT NULL REFERENCES users(id) ON DELETE CASCADE,
        schedule_id bigint NOT NULL REFERENCES schedule_history(id),
        created_at timestamptz NOT NULL,
        read_at timestamptz
    );
    CREATE INDEX IF NOT EXISTS history_unread_idx ON notification_history(user_id, id)
        WHERE read_at IS NULL;

    IF EXISTS (SELECT FROM information_schema.columns WHERE table_schema = current_schema()
               AND table_name = 'schedule' AND column_name = 'is_current') THEN
        INSERT INTO schedule_history
            SELECT s.id, p.payload, s.days_hash, s.updated_at
            FROM schedule s JOIN schedule_payloads p USING (id) WHERE NOT s.is_current;
        WITH archived AS (
            DELETE FROM notifications WHERE schedule_id IN (SELECT id FROM schedule_history)
            RETURNING id, user_id, schedule_id, created_at, read_at
        ) INSERT INTO notification_history SELECT * FROM archived;
        DELETE FROM schedule WHERE NOT is_current;
        DROP VIEW schedule_payloads;
        ALTER TABLE schedule DROP COLUMN is_current, ALTER COLUMN date_start TYPE timestamp,
            ALTER COLUMN date_end TYPE timestamp, ALTER COLUMN details SET DEFAULT '{}';
        ALTER TABLE notifications RENAME CONSTRAINT notifications_user_id_schedule_id_key
            TO notifications_user_schedule_uq;
    END IF;
    CREATE TABLE IF NOT EXISTS schedule (
        id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
        group_id bigint REFERENCES groups(id),
        professor_id bigint REFERENCES professors(id),
        date_start timestamp NOT NULL,
        date_end timestamp NOT NULL,
        is_odd boolean NOT NULL,
        days jsonb NOT NULL,
        days_hash text NOT NULL,
        details jsonb NOT NULL DEFAULT '{}',
        updated_at timestamptz NOT NULL DEFAULT now(),
        CHECK (num_nulls(group_id, professor_id) = 1)
    );
    CREATE UNIQUE INDEX IF NOT EXISTS schedule_group_date_uq
        ON schedule(group_id, date_start) WHERE group_id IS NOT NULL;
    CREATE UNIQUE INDEX IF NOT EXISTS schedule_professor_date_uq
        ON schedule(professor_id, date_start) WHERE professor_id IS NOT NULL;
    CREATE INDEX IF NOT EXISTS schedule_due_idx ON schedule(updated_at);
    CREATE OR REPLACE VIEW schedule_payloads AS
        SELECT id, details || jsonb_build_object('days', days, 'week', jsonb_build_object(
            'date_start', to_char(date_start, 'YYYY.MM.DD'),
            'date_end', to_char(date_end, 'YYYY.MM.DD'), 'is_odd', is_odd)) AS payload
        FROM schedule;
    CREATE TABLE IF NOT EXISTS notifications (
        id bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
        user_id bigint NOT NULL REFERENCES users(id) ON DELETE CASCADE,
        schedule_id bigint NOT NULL REFERENCES schedule(id),
        created_at timestamptz NOT NULL DEFAULT now(),
        read_at timestamptz
    );
    CREATE UNIQUE INDEX IF NOT EXISTS notifications_user_schedule_uq
        ON notifications(user_id, schedule_id);
    CREATE INDEX IF NOT EXISTS notifications_unread_idx
        ON notifications(user_id, id) WHERE read_at IS NULL;
    CREATE OR REPLACE VIEW unread_changes AS
        SELECT n.id, n.user_id, p.payload FROM notifications n
        JOIN schedule_payloads p ON p.id = n.schedule_id WHERE n.read_at IS NULL
        UNION ALL
        SELECT n.id, n.user_id, p.payload FROM notification_history n
        JOIN schedule_history p ON p.id = n.schedule_id WHERE n.read_at IS NULL;
END
$schema$
)sql";

}
