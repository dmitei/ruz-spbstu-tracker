#pragma once

#include <memory>
#include <string>
#include <vector>

#include <client/app/client_controller.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>

namespace client {

  class TuiView {
  public:
    explicit TuiView(std::shared_ptr<ClientController> controller);

    void run();

  private:
    ftxui::Component create_header_component();
    ftxui::Component create_schedule_tab();
    ftxui::Component create_catalog_tab();

    ftxui::Element render_lesson(const common::LessonItem& lesson, bool is_important);
    ftxui::Element render_day(const common::DaySchedule& day);

    std::shared_ptr<ClientController> controller_;
    ftxui::ScreenInteractive screen_;

    int active_tab_ = 0;
    int catalog_type_ = 0; // 0 = Группы, 1 = Преподаватели

    int selected_faculty_ = 0;
    int selected_group_ = 0;
    int selected_teacher_ = 0;
  };

}