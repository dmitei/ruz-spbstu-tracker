#include <client/ui/tui_view.hpp>

#include <algorithm>
#include <ftxui/component/event.hpp>

namespace client {

  using namespace ftxui;

  TuiView::TuiView(std::shared_ptr<ClientController> controller) :
    controller_(std::move(controller)),
    screen_(ScreenInteractive::Fullscreen()) {

    controller_->set_on_state_changed([this]() {
      screen_.PostEvent(Event::Custom);
    });
  }

  Element TuiView::render_lesson(const common::LessonItem& lesson, bool is_important) {
    std::string time_str = lesson.time_start + " - " + lesson.time_end;
    std::string type_str = lesson.typeObj.has_value() ? ("[" + lesson.typeObj->abbr + "] ") : "";

    std::string rooms_str;
    for (size_t i = 0; i < lesson.auditories.size(); ++i) {
      if (i > 0) rooms_str += ", ";
      rooms_str += lesson.auditories[i].name;
      if (lesson.auditories[i].building.has_value()) {
        rooms_str += " (" + lesson.auditories[i].building->name + ")";
      }
    }

    std::string teachers_str;
    for (size_t i = 0; i < lesson.teachers.size(); ++i) {
      if (i > 0) teachers_str += ", ";
      teachers_str += lesson.teachers[i].full_name;
    }

    auto subject_el = text((is_important ? "★ " : "  ") + type_str + lesson.subject) | bold;
    if (is_important) {
      subject_el = subject_el | color(Color::Gold1);
    } else {
      subject_el = subject_el | color(Color::White);
    }

    auto content = vbox({
        hbox({
            text(time_str) | bold | color(Color::Cyan),
            separator(),
            subject_el,
        }),
        hbox({
            text("   Ауд: ") | dim,
            text(rooms_str.empty() ? "—" : rooms_str) | color(Color::GrayLight),
            text("  |  Преп: ") | dim,
            text(teachers_str.empty() ? "—" : teachers_str) | color(Color::GrayLight),
        }),
    });

    if (is_important) {
      return content | borderLight | color(Color::Gold1);
    }
    return content;
  }

  Element TuiView::render_day(const common::DaySchedule& day) {
    static const char* weekday_names[] = {
        "", "ПОНЕДЕЛЬНИК", "ВТОРНИК", "СРЕДА", "ЧЕТВЕРГ", "ПЯТНИЦА", "СУББОТА", "ВОСКРЕСЕНЬЕ"};

    std::string day_title = (day.weekday >= 1 && day.weekday <= 7)
                                ? weekday_names[day.weekday]
                                : ("День " + std::to_string(day.weekday));
    day_title += " (" + day.date + ")";

    Elements lesson_elements;
    if (day.lessons.empty()) {
      lesson_elements.push_back(text("  Нет занятий") | dim);
    } else {
      for (const auto& lesson : day.lessons) {
        bool important = controller_->is_lesson_important(lesson);
        lesson_elements.push_back(render_lesson(lesson, important));
      }
    }

    return vbox({
        text(day_title) | bold | color(Color::YellowLight),
        separator(),
        vbox(std::move(lesson_elements)),
    }) | border | flex;
  }

  Component TuiView::create_header_component() {
    auto btn_prev = Button(" < Пред. неделя ", [this]() { controller_->prev_week(); });
    auto btn_curr = Button(" Текущая ", [this]() { controller_->reset_to_current_week(); });
    auto btn_next = Button(" След. неделя > ", [this]() { controller_->next_week(); });
    auto btn_sync = Button(" ↻ Обновить ", [this]() { controller_->reload_current_schedule(); });

    auto nav_buttons = Container::Horizontal({btn_prev, btn_curr, btn_next, btn_sync});

    return Renderer(nav_buttons, [this, nav_buttons]() {
      auto state = controller_->get_state();

      std::string week_title = "Неделя: (текущая)";
      if (state.current_schedule.has_value()) {
        const auto& w = state.current_schedule->week;
        week_title = "Неделя: " + w.date_start + " — " + w.date_end +
                     (w.is_odd ? " [нечётная]" : " [чётная]");
      }

      std::string target_title = state.active_target_name.empty()
                                     ? "Объект не выбран"
                                     : (state.active_target_name + " (" +
                                        (state.active_target_type == "teacher" ? "Преподаватель" : "Группа") + ")");

      return vbox({
          hbox({
              text(" RUZ SPbSTU Tracker ") | bold | color(Color::Cyan),
              text(" | Пользователь: ") | dim,
              text(state.username) | bold,
              text(" | Статус: ") | dim,
              text(state.is_loading ? "Загрузка..." : state.status_message) |
                  color(state.is_loading ? Color::Yellow : Color::Green),
              filler(),
              text("[1] Расписание  [2] Каталог  [ [ / ] ] Недели  [R] Обновить  [Q] Выход ") | dim,
          }),
          separator(),
          hbox({
              vbox({
                  text(target_title) | bold | color(Color::Green),
                  text(week_title) | dim,
              }),
              filler(),
              nav_buttons->Render(),
          }),
      });
    });
  }

  Component TuiView::create_schedule_tab() {
    auto btn_remove_fav = Button(" [X] Удалить из избранного ", [this]() {
      auto state = controller_->get_state();
      for (const auto& fav : state.favorites) {
        if (fav.type == state.active_target_type && fav.object.id == state.active_target_id) {
          controller_->remove_favorite(fav.id);
          break;
        }
      }
    });

    auto btn_toggle_important = Button(" [*] Отметить/снять важность первого занятия ", [this]() {
      auto state = controller_->get_state();
      if (state.current_schedule.has_value() && !state.current_schedule->days.empty()) {
        for (const auto& day : state.current_schedule->days) {
          if (!day.lessons.empty()) {
            controller_->toggle_important_lesson(day.lessons.front());
            break;
          }
        }
      }
    });

    auto controls = Container::Horizontal({btn_remove_fav, btn_toggle_important});

    return Renderer(controls, [this, controls]() {
      auto state = controller_->get_state();

      // Левая колонка: Избранное
      Elements fav_elements;
      fav_elements.push_back(text(" ИЗБРАННОЕ ") | bold | color(Color::YellowLight));
      fav_elements.push_back(separator());

      if (state.favorites.empty()) {
        fav_elements.push_back(text("Список пуст") | dim);
        fav_elements.push_back(text("Добавьте группу") | dim);
        fav_elements.push_back(text("во вкладке Каталог") | dim);
      } else {
        for (const auto& fav : state.favorites) {
          bool is_active = (fav.type == state.active_target_type && fav.object.id == state.active_target_id);

          auto line = text((is_active ? "> " : "  ") + fav.object.name);
          if (is_active) {
            line = line | color(Color::Green) | bold;
          }
          fav_elements.push_back(line);
        }
      }

      auto left_panel = vbox(std::move(fav_elements)) | size(WIDTH, GREATER_THAN, 24) | border;

      Elements days_elements;
      if (!state.current_schedule.has_value() || state.current_schedule->days.empty()) {
        if (state.is_loading) {
          days_elements.push_back(text("Загрузка расписания...") | dim | center);
        } else {
          days_elements.push_back(text("Нет данных расписания. Выберите группу в каталоге.") | dim | center);
        }
      } else {
        for (const auto& day : state.current_schedule->days) {
          days_elements.push_back(render_day(day));
        }
      }

      auto right_panel = vbox({
          vbox(std::move(days_elements)) | flex | yframe,
          separator(),
          controls->Render() | center,
      }) | flex;

      return hbox({
          left_panel,
          right_panel | flex,
      });
    });
  }

  Component TuiView::create_catalog_tab() {
    static const std::vector<std::string> catalog_tabs = {" Учебные группы ", " Преподаватели "};
    auto tab_toggle = Toggle(&catalog_tabs, &catalog_type_);

    auto btn_add_fav = Button(" ⭐ Добавить в избранное ", [this]() {
      auto state = controller_->get_state();
      if (catalog_type_ == 0) {
        if (selected_faculty_ >= 0 && selected_faculty_ < static_cast<int>(state.faculties.size())) {
          const auto& grps = state.faculties[selected_faculty_].groups;
          if (selected_group_ >= 0 && selected_group_ < static_cast<int>(grps.size())) {
            controller_->add_favorite("group", grps[selected_group_].id);
          }
        }
      } else {
        if (selected_teacher_ >= 0 && selected_teacher_ < static_cast<int>(state.teachers.size())) {
          controller_->add_favorite("teacher", state.teachers[selected_teacher_].id);
        }
      }
    });

    auto btn_view_sched = Button(" 📅 Открыть расписание ", [this]() {
      auto state = controller_->get_state();
      if (catalog_type_ == 0) {
        if (selected_faculty_ >= 0 && selected_faculty_ < static_cast<int>(state.faculties.size())) {
          const auto& grps = state.faculties[selected_faculty_].groups;
          if (selected_group_ >= 0 && selected_group_ < static_cast<int>(grps.size())) {
            controller_->select_target("group", grps[selected_group_].id, grps[selected_group_].name);
            active_tab_ = 0; // Переход на вкладку расписания
          }
        }
      } else {
        if (selected_teacher_ >= 0 && selected_teacher_ < static_cast<int>(state.teachers.size())) {
          controller_->select_target("teacher", state.teachers[selected_teacher_].id, state.teachers[selected_teacher_].full_name);
          active_tab_ = 0;
        }
      }
    });

    auto action_buttons = Container::Horizontal({btn_add_fav, btn_view_sched});

    auto catalog_container = Container::Vertical({
        tab_toggle,
        action_buttons,
    });

    return Renderer(catalog_container, [this, tab_toggle, action_buttons]() {
      auto state = controller_->get_state();

      Elements list_elements;

      if (catalog_type_ == 0) {
        list_elements.push_back(text("Список институтов и групп:") | bold | color(Color::Cyan));
        list_elements.push_back(separator());

        for (size_t f_idx = 0; f_idx < state.faculties.size(); ++f_idx) {
          const auto& fac = state.faculties[f_idx];
          list_elements.push_back(text("[" + fac.faculty.abbr + "] " + fac.faculty.name) | bold | color(Color::YellowLight));

          for (size_t g_idx = 0; g_idx < fac.groups.size(); ++g_idx) {
            const auto& grp = fac.groups[g_idx];
            bool selected = (static_cast<int>(f_idx) == selected_faculty_ && static_cast<int>(g_idx) == selected_group_);

            auto row = hbox({
                text(selected ? "  ▶ " : "    "),
                text(grp.name) | (selected ? bold : dim),
                text(" (Курс " + std::to_string(grp.level) + ", " + grp.type + ")") | dim,
            });

            if (selected) {
              row = row | color(Color::Green);
            }
            list_elements.push_back(row);
          }
        }
      } else {
        list_elements.push_back(text("Список преподавателей:") | bold | color(Color::Cyan));
        list_elements.push_back(separator());

        for (size_t t_idx = 0; t_idx < state.teachers.size(); ++t_idx) {
          const auto& tch = state.teachers[t_idx];
          bool selected = (static_cast<int>(t_idx) == selected_teacher_);

          auto row = hbox({
              text(selected ? "  ▶ " : "    "),
              text(tch.full_name) | (selected ? bold : dim),
              text(tch.chair.empty() ? "" : (" — " + tch.chair)) | dim,
          });

          if (selected) {
            row = row | color(Color::Green);
          }
          list_elements.push_back(row);
        }
      }

      return vbox({
          tab_toggle->Render() | center,
          separator(),
          vbox(std::move(list_elements)) | flex | yframe | border,
          separator(),
          action_buttons->Render() | center,
      }) | flex;
    });
  }

  void TuiView::run() {
    auto header = create_header_component();
    auto schedule_tab = create_schedule_tab();
    auto catalog_tab = create_catalog_tab();

    auto tab_content = Container::Tab({schedule_tab, catalog_tab}, &active_tab_);

    auto main_container = Container::Vertical({
        header,
        tab_content,
    });

    auto main_renderer = Renderer(main_container, [header, tab_content]() {
      return vbox({
          header->Render(),
          tab_content->Render() | flex,
      });
    });

    auto global_handler = CatchEvent(main_renderer, [this](Event event) {
      if (event == Event::Character('q') || event == Event::Character('Q') || event == Event::Escape) {
        screen_.ExitLoopClosure()();
        return true;
      }
      if (event == Event::Character('1')) {
        active_tab_ = 0;
        return true;
      }
      if (event == Event::Character('2')) {
        active_tab_ = 1;
        return true;
      }
      if (event == Event::Character('[') || event == Event::Character('{')) {
        controller_->prev_week();
        return true;
      }
      if (event == Event::Character(']') || event == Event::Character('}')) {
        controller_->next_week();
        return true;
      }
      if (event == Event::Character('r') || event == Event::Character('R')) {
        controller_->reload_current_schedule();
        return true;
      }
      return false;
    });

    screen_.Post([this]() {
      controller_->start();
      controller_->refresh_data();
    });

    screen_.Loop(global_handler);
  }

}