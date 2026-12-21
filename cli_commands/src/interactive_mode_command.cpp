#include <cstdint>
#include <algorithm>
#include <ftxui/component/component.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>
#include <string>
#include <optional>

#include "interactive_mode_command.hpp"

#include "device_structs.hpp"
#include "device_registry.hpp"
#include "logger.hpp"
#include "devices.hpp"

static bool should_show_log(quill::LogLevel level, int filter_index) {
    if (filter_index == 1) { // Информационные сообщения и выше
        return level >= quill::LogLevel::Info;
    }
    if (filter_index == 2) { // Предупреждения и ошибки
        return level >= quill::LogLevel::Warning;
    }
    return true; // 0 - Все логи
}

namespace fs = std::filesystem;

// Функция для получения списка файлов и папок в директории
static std::vector<std::string> get_directory_contents(const fs::path& current_path) {
    std::vector<std::string> entries;
    
    // Добавляем пункт возврата назад, если мы не в корне
    if (current_path.has_parent_path() && current_path != current_path.root_path()) {
        entries.push_back(".. [Вверх]");
    }

    try {
        for (const auto& entry : fs::directory_iterator(current_path)) {
            std::string name = entry.path().filename().string();
            if (entry.is_directory()) {
                entries.push_back("[" + name + "]"); // Помечаем папки скобками
            } else {
                entries.push_back(name);
            }
        }
    } catch (const std::exception& e) {
        entries.push_back("Ошибка доступа: " + std::string(e.what()));
    }

    // Сортируем для удобства (папки обычно выше, но тут простая сортировка)
    std::sort(entries.begin(), entries.end());
    return entries;
}

static int interactive_interface(bool fullscreen = false) {
    using namespace ftxui;

    auto screen = fullscreen ? ScreenInteractive::Fullscreen() : ScreenInteractive::TerminalOutput();

    // Переменная управления экраном: 0 - Главное меню, 1 - Настройки
    int active_tab = 0;

    // Переменная для отслеживания состояния (какая кнопка нажата)
    std::string status_message = "Выберите действие...";

    // Переменная для хранения индекса выбранного устройства
    int device_selected = 0;

    // Keep the exact selection, including its HID path, across operations.
    std::optional<DeviceInfo> selected_device;
    const DeviceDescriptor* selected_descriptor = nullptr;

    // Создаем два вектора для синхронизации имени и информации об устройстве
    std::vector<DeviceInfo> device_infos;
    std::vector<std::string> device_names;

    // Путь к файлу конфига
    std::string selected_file_path = "";

    // Ввод номера слоя для LED и точное количество слоёв для чтения.
    std::string layer = "";
    std::vector<std::string> read_layer_choices;
    for (size_t i = 1; i <= default_read_layers; ++i) {
        read_layer_choices.push_back(std::to_string(i));
    }
    int read_layer_index = static_cast<int>(default_read_layers) - 1;
    auto read_layers_selector = Toggle(
        &read_layer_choices, &read_layer_index
    );

    // И другие настройки подсветки
    int selected_color = 6; // По умолчанию: «Голубой»
    int selected_mode = 0; // По умолчанию: «Выключена»
    const std::vector<std::string> all_color_options = {
        "Белый",
        "Красный",
        "Оранжевый",
        "Желтый",
        "Зеленый",
        "Голубой",
        "Синий",
        "Фиолетовый",
    };
    std::vector<std::string> color_options = all_color_options;
    int preferred_color = selected_color;
    const std::vector<std::string> all_mode_options = {
        "Выключена",
        "Фон",
        "Шок-1",
        "Шок-2",
        "Нажатие",
    };
    std::vector<std::string> mode_options = all_mode_options;

    // --- ЭКРАН 1: ГЛАВНОЕ МЕНЮ ---
    auto btn_choose_dev = Button("Выбрать устройство", [&] {
        status_message = "Пользователь нажал кнопку «Выбрать устройство».";
        LOG_D("Пользователь нажал кнопку «Выбрать устройство».");
        std::map<DeviceInfo, std::string> devices;
        try {
            devices = DeviceFactory::enumerate_devices();
        } catch (const std::exception& e) {
            LOG_E("Ошибка поиска устройств: {}", e.what());
            status_message = "Не удалось получить список устройств. См. логи.";
            return;
        }
        device_infos.clear();
        device_names.clear();
        device_selected = 0;
        for (const auto& [key, value] : devices) {
            device_infos.push_back(key);   // Для логики
            device_names.push_back(value); // Для отображения в FTXUI
        }
        active_tab = 1;
    });
    auto btn_file = Button("Выбрать файл конфига", [&] {
        active_tab = 2;
        status_message = "Пользователь нажал кнопку «Выбрать файл конфига».";
        LOG_D("Пользователь нажал кнопку «Выбрать файл конфига».");
    });
    auto btn_read = Button("Прочитать конфиг", [&] {
        LOG_D("Пользователь нажал кнопку «Прочитать конфиг».");
        if (selected_descriptor && !selected_descriptor->capabilities.read_config) {
            status_message = "Чтение конфигурации не поддерживается этим устройством.";
            LOG_W("Чтение конфигурации не поддерживается этим устройством.");
            return;
        }
        if (selected_device && !selected_file_path.empty()) {
            status_message = read_device_config(selected_device->vendor_id, selected_device->product_id,
                selected_file_path, selected_device->path, selected_device->serial_number,
                static_cast<size_t>(read_layer_index + 1)) == 0
                ? "Конфигурация прочитана."
                : "Ошибка чтения конфигурации. См. логи.";
        } else {
            if (!selected_device) {
                LOG_W("Устройство не выбрано!");
                status_message = "Выберите устройство!";
            } else {
                LOG_W("Конфиг не выбран!");
                status_message = "Выберите конфиг!";
            }
        }
    });
    auto btn_write = Button("Записать конфиг", [&] {
        LOG_D("Пользователь нажал кнопку «Записать конфиг».");
        if (selected_descriptor && !selected_descriptor->capabilities.write_config) {
            status_message = "Запись конфигурации не поддерживается этим устройством.";
            LOG_W("Запись конфигурации не поддерживается этим устройством.");
            return;
        }
        if (selected_device && !selected_file_path.empty()) {
            status_message = write_device_config(selected_device->vendor_id, selected_device->product_id,
                selected_file_path, selected_device->path, selected_device->serial_number) == 0
                ? "Конфигурация записана."
                : "Ошибка записи конфигурации. См. логи.";
        } else {
            if (!selected_device) {
                LOG_W("Устройство не выбрано!");
                status_message = "Выберите устройство!";
            } else {
                LOG_W("Конфиг не выбран!");
                status_message = "Выберите конфиг!";
            }
        }
    });
    auto btn_led_settings = Button("Настройки подсветки", [&] {
        if (selected_descriptor && !selected_descriptor->capabilities.led) {
            status_message = "Настройка подсветки не поддерживается этим устройством.";
            return;
        }
        active_tab = 3;
        status_message = "Пользователь нажал кнопку «Настройки подсветки».";
        LOG_D("Пользователь нажал кнопку «Настройки подсветки».");
    });
    auto btn_program_led = Button("Запрограммировать подсветку", [&] {
        status_message = "Пользователь нажал кнопку «Запрограммировать подсветку».";
        LOG_D("Пользователь нажал кнопку «Запрограммировать подсветку».");
        if (selected_descriptor && !selected_descriptor->capabilities.led) {
            status_message = "Управление подсветкой не поддерживается этим устройством.";
            return;
        }
        int layer_num = 0;
        bool ok = true;
        if (!selected_device) {
            LOG_W("Устройство не выбрано!");
            status_message = "Выберите устройство!";
            ok = false;
        }
        try {
            size_t parsed = 0;
            layer_num = std::stoi(layer, &parsed);
            const auto max_layers = selected_descriptor
                ? selected_descriptor->capabilities.max_layers : default_read_layers;
            if (parsed != layer.size() || layer_num < 1 ||
                static_cast<size_t>(layer_num) > max_layers) {
                throw std::runtime_error("Недопустимый номер слоя.");
            }
        } catch(...) {
            LOG_E("Проверьте ввод номера слоя.");
            status_message = "Некорректный номер слоя.";
            ok = false;
        }
        auto color = magic_enum::enum_cast<LedColor>(selected_color);
        auto mode = magic_enum::enum_cast<LedMode>(selected_mode);
        if (!color.has_value() || !mode.has_value()) {
            ok = false;
        }
        if (ok) {
            status_message = program_led(selected_device->vendor_id, selected_device->product_id,
                static_cast<uint8_t>(layer_num), mode.value(), color.value(),
                selected_device->path, selected_device->serial_number) == 0
                ? "Подсветка запрограммирована."
                : "Ошибка программирования подсветки. См. логи.";
        }
    });
    auto btn_logs = Button("Логи", [&] {
        active_tab = 4;
        status_message = "Пользователь нажал кнопку «Логи».";
        LOG_D("Пользователь нажал кнопку «Логи».");
    });
    auto btn_exit = Button("Выход", [&] {
        LOG_D("Пользователь нажал кнопку «Выход».");
        screen.ExitLoopClosure()();
    });

    auto menu_container_device_file = Container::Horizontal({
        btn_choose_dev,
        btn_file,
    });

    auto menu_container_read_write = Container::Horizontal({
        btn_read,
        btn_write,
    });

    auto menu_container_led = Container::Horizontal({
        btn_led_settings,
        btn_program_led,
    });

    auto menu_container = Container::Vertical({
        menu_container_device_file,
        read_layers_selector,
        menu_container_read_write,
        menu_container_led,
        btn_logs,
        btn_exit,
    });

    auto menu_renderer = Renderer(menu_container, [&] {
        return vbox({
            text("=== ГЛАВНОЕ МЕНЮ ===") | bold | color(Color::Blue) | center,
            separator(),
            vbox({
                hbox({
                    btn_choose_dev->Render() | flex,
                    btn_file->Render() | flex,
                }),
                hbox({
                    text("Слоёв для чтения: ") | flex,
                    read_layers_selector->Render() | flex,
                }),
                hbox({
                    btn_read->Render() | flex,
                    btn_write->Render() | flex,
                }),
                hbox({
                    btn_led_settings->Render() | flex,
                    btn_program_led->Render() | flex,
                }),
                btn_logs->Render(),
                btn_exit->Render(),
            }) | center,
            filler(),
            separator(),
            text(status_message) | color(Color::Green) | center,
        }) | border;
    });

    // --- ЭКРАН 2: МЕНЮ ВЫБОРА УСТРОЙСТВА ---
    MenuOption devices_option;
    devices_option.on_enter = [&] { // Закрыть меню при нажатии Enter
        active_tab = 0;
        status_message = "Вы вернулись в главное меню. Выберите действие...";
        if (device_selected < 0 || static_cast<size_t>(device_selected) >= device_infos.size()) {
            status_message = "Нет выбранного HID-интерфейса.";
            return;
        }
        const auto& candidate = device_infos[device_selected];
        const auto* descriptor = find_device_descriptor(candidate.vendor_id, candidate.product_id);
        if (!descriptor) {
            status_message = "Неизвестная модель устройства.";
            return;
        }
        if (!selected_descriptor || selected_descriptor->capabilities.led_color) {
            preferred_color = selected_color;
        }
        selected_device = candidate;
        selected_descriptor = descriptor;
        const auto& caps = descriptor->capabilities;

        read_layer_choices.clear();
        for (size_t i = 1; i <= caps.max_layers; ++i) {
            read_layer_choices.push_back(std::to_string(i));
        }
        read_layer_index = std::clamp(read_layer_index, 0, static_cast<int>(read_layer_choices.size()) - 1);

        mode_options = all_mode_options;
        mode_options.resize(std::min(mode_options.size(),
            static_cast<size_t>(caps.max_native_led_mode) + 1));
        selected_mode = std::clamp(selected_mode, 0, static_cast<int>(mode_options.size()) - 1);

        color_options = caps.led_color ? all_color_options
                                       : std::vector<std::string>{"Не поддерживается"};
        selected_color = caps.led_color ? std::clamp(preferred_color, 0,
            static_cast<int>(color_options.size()) - 1) : 0;

        status_message = "Выбрано устройство " + std::string(descriptor->name) + ".";
        if (!caps.read_config) {
            status_message += " Чтение конфигурации не поддерживается.";
        }
        LOG_D("Пользователь выбрал устройство {}.", device_names[device_selected].c_str());
    };
    // Передаем вектор строк отображения
    auto devices_menu = Menu(&device_names, &device_selected, devices_option);
    auto btn_back_devices = Button("Вернуться в меню", [&]() {
        active_tab = 0;
        status_message = "Вы вернулись в главное меню. Выберите действие...";
        LOG_D("Пользователь нажал кнопку «Вернуться в меню».");
    });
    // Объединяем меню и кнопку в вертикальный контейнер
    // Это позволяет перемещаться между ними с помощью стрелок (Вверх/Вниз)
    auto devices_container = Container::Vertical({
        devices_menu,
        btn_back_devices,
    });
    // Отрисовка интерфейса (Renderer)
    auto devices_renderer = Renderer(devices_container, [&] {
        return vbox({
            text("=== УСТРОЙСТВА ===") | bold | color(Color::Blue) | center,
            separator(),
            //window(text(" Список устройств "), devices_menu->Render()),
            devices_menu->Render(),
            filler(),
            btn_back_devices->Render() | center,
            separator(),
            text(status_message) | color(Color::Green) | center,
        }) | border;
    });

    // --- ЭКРАН 3: ВЫБОР ФАЙЛА ---
    fs::path current_path = fs::current_path(); // Начинаем с текущей директории
    std::vector<std::string> dir_contents_menu_entries = get_directory_contents(current_path);
    int file_selected = 0;
    std::string new_file_name = ""; // Переменная для хранения имени нового файла

    // 1. Компонент меню для выбора существующих файлов
    MenuOption file_select_option;
    // Определяем действие при нажатии Enter
    file_select_option.on_enter = [&] {
        if (dir_contents_menu_entries.empty() || file_selected >= dir_contents_menu_entries.size()) return;

        std::string chosen = dir_contents_menu_entries[file_selected];

        if (chosen == ".. [Вверх]") {
            current_path = current_path.parent_path();
            file_selected = 0;
        } else if (chosen.front() == '[' && chosen.back() == ']') {
            // Это папка, переходим внутрь
            std::string dir_name = chosen.substr(1, chosen.size() - 2);
            current_path /= dir_name;
            file_selected = 0;
        } else {
            // Это файл, фиксируем выбор и выходим
            selected_file_path = (current_path / chosen).string();
            active_tab = 0;
            status_message = std::format("Пользователь выбрал файл «{}».", chosen);
            LOG_D("{}", status_message);
            return;
        }

        // Обновляем список файлов для новой директории
        dir_contents_menu_entries = get_directory_contents(current_path);
    };
    auto file_select_menu = Menu(&dir_contents_menu_entries, &file_selected, file_select_option);

    // 2. Компонент ввода для создания нового файла
    InputOption input_option;
    input_option.on_enter = [&] {
        if (!new_file_name.empty()) {
            selected_file_path = (current_path / new_file_name).string();
            active_tab = 0;
        }
    };
    auto file_input = Input(&new_file_name, "Введите имя нового файла...", input_option);

    // 3. Кнопка подтверждения создания файла
    auto create_button = Button("Создать", [&] {
        if (!new_file_name.empty()) {
            selected_file_path = (current_path / new_file_name).string();
            active_tab = 0;
        }
    });

    // Объединяем ввод и кнопку в горизонтальный блок
    auto input_container = Container::Horizontal({file_input, create_button});

    // Объединяем меню навигации и блок ввода вертикально, чтобы между ними можно было переключаться по Tab/стрелочкам
    auto file_select_and_create_container = Container::Vertical({file_select_menu, input_container});
    
    // Кнопка возврата в предыдущее меню
    auto btn_back_file_select = Button("Вернуться в меню", [&] {
        active_tab = 0;
        status_message = "Вы вернулись в главное меню. Выберите действие...";
        LOG_D("Пользователь нажал кнопку «Вернуться в меню».");
    });

    // Объединяем все в вертикальный контейнер
    // Это позволяет перемещаться между элементами с помощью стрелок (Вверх/Вниз)
    auto file_select_main_container = Container::Vertical({
        file_select_and_create_container,
        btn_back_file_select,
    });
    // Отрисовка интерфейса
    auto file_select_renderer = Renderer(file_select_main_container, [&] {
        return vbox({
            text(" Выбор или создание файла ") | bold | color(Color::Blue),
            text(" Текущий путь: " + current_path.string()) | dim,
            separator(),
            
            // Список файлов
            text(" Существующие файлы и папки:") | bold,
            file_select_menu->Render() | frame | vscroll_indicator | size(HEIGHT, LESS_THAN, 12),
            separator(),
            
            // Поле для нового файла
            text(" Или создайте новый файл в этой папке:") | bold,
            hbox({
                text(" Имя файла: "),
                file_input->Render() | border | flex,
                filler(),
                create_button->Render()
            }),
            filler(),
            btn_back_file_select->Render() | center,
            separator(),
            
            text(" Навигация: Tab / Стрелочки для перемещения между блоками. Enter для подтверждения.") | color(Color::Green)
        }) | border;
    });

    // --- ЭКРАН 4: НАСТРОЙКИ ПОДСВЕТКИ ---
    // 2. Компонент ввода для выбора слоя
    InputOption layer_input_option;
    auto layer_input = Input(&layer, "Введите номер слоя...", layer_input_option);
    
    // Радиокнопки (выбор одного цвета из списка)
    int last_color = selected_color;
    // Настройка радиокнопок с ведением лога
    auto radio_color = Radiobox(&color_options, &selected_color);
    auto radio_color_with_log = CatchEvent(radio_color, [&](Event event) {
        // Игнорируем перемещение мыши
        if (event.is_mouse() && event.mouse().motion == Mouse::Moved) {
            return false;
        }
        if (selected_color != last_color &&
            selected_color >= 0 && static_cast<size_t>(selected_color) < color_options.size() &&
            ((event == Event::Return || event == Event::Character(' ') || event.is_mouse()))) {
            LOG_D("Цвет изменен на: {}", color_options[selected_color]);
            last_color = selected_color; // Обновляем предыдущее состояние
        }
        return false;
    });

    // Радиокнопки (выбор одного режима подсветки из списка)
    int last_mode = selected_mode;
    // Настройка радиокнопок с ведением лога
    auto radio_mode = Radiobox(&mode_options, &selected_mode);
    auto radio_mode_with_log = CatchEvent(radio_mode, [&](Event event) {
        // Игнорируем перемещение мыши
        if (event.is_mouse() && event.mouse().motion == Mouse::Moved) {
            return false;
        }
        if (selected_mode != last_mode &&
            selected_mode >= 0 && static_cast<size_t>(selected_mode) < mode_options.size() &&
            ((event == Event::Return || event == Event::Character(' ') || event.is_mouse()))) {
            LOG_D("Режим подсветки изменен на: {}", mode_options[selected_mode]);
            last_mode = selected_mode; // Обновляем предыдущее состояние
        }
        return false;
    });

    auto btn_back_settings = Button("Вернуться в меню", [&] {
        active_tab = 0;
        status_message = "Вы вернулись в главное меню. Выберите действие...";
        LOG_D("Пользователь нажал кнопку «Вернуться в меню».");
    });
    
    auto settings_container = Container::Vertical({
        // ВАЖНО: помещаем обёрнутые компоненты (*_with_log) в контейнер.
        layer_input,
        radio_color_with_log,
        radio_mode_with_log,
        btn_back_settings,
    });

    auto settings_renderer = Renderer(settings_container, [&] {
        return vbox({
            text("=== НАСТРОЙКИ ПОДСВЕТКИ ===") | bold | color(Color::Yellow) | center,
            separator(),

            text("Номер слоя:") | bold,
            layer_input->Render(),
            separator(),

            text("Цвет подсветки:") | bold,
            radio_color_with_log->Render(),
            separator(),
                        
            text("Режим подсветки:") | bold,
            radio_mode_with_log->Render(),
            separator(),

            filler(),
            btn_back_settings->Render() | center,
            separator(),
            text(status_message) | color(Color::Green) | center,
        }) | border;
    });

    // --- ЭКРАН 5: МЕНЮ ЛОГОВ ---
    // Фильтрация логов в интерфейсе
    int selected_filter = 1; // 0 - Все, 1 - Информация и выше, 2 - Предупреждения и ошибки
    int last_selected_filter = selected_filter;
    std::vector<std::string> filter_options = {
        " Все логи ",
        " Информационные и выше ",
        " Предупреждения/ошибки "
    };

    int current_scroll_index = -1;  // -1 означает "Автоскролл включен (смотрим самый низ)"
    bool auto_scroll = true;        // Флаг следования за новыми логами
    int last_known_size = 0; 

    auto log_filter_selector = Radiobox(&filter_options, &selected_filter);
    auto log_filter_selector_with_event = CatchEvent(log_filter_selector, [&](Event event) {
        // Игнорируем перемещение мыши
        if (event.is_mouse() && event.mouse().motion == Mouse::Moved) {
            return false;
        }
        if (selected_filter != last_selected_filter &&
            ((event == Event::Return || event == Event::Character(' ') || event.is_mouse()))) {
            LOG_D("Режим отображения логов изменен на: {}", filter_options[selected_filter]);
            last_selected_filter = selected_filter; // Обновляем предыдущее состояние

            current_scroll_index = -1; // Сброс автоскролла
            auto_scroll = true;
            last_known_size = 0; 
        }
        return false;
    });

    auto btn_back_logs = Button("Вернуться в меню", [&] {
        active_tab = 0;
        status_message = "Вы вернулись в главное меню. Выберите действие...";
        LOG_D("Пользователь нажал кнопку «Вернуться в меню».");
    });
    
    auto log_viewer_renderer = Renderer([&] {
        // Создаём контейнер для элементов интерфейса FTXUI
        Elements log_elements;
        // Временный вектор отфильтрованных логов, чтобы корректно определить нужный и установить на него фокус.
        std::vector<LogEntry> filtered_lines;
        
        // Безопасно копируем строки из глобального вектора под защитой мьютекса.
        {
            std::lock_guard<std::mutex> lock(_cached_log_statements_mutex);

            for (const auto& entry : _cached_log_statements) {
                if (should_show_log(entry.level, selected_filter)) {
                    filtered_lines.push_back(entry);
                }
            }
        }

        // Отслеживаем появление новых логов
        int current_size = (int)filtered_lines.size();
        if (current_size != last_known_size) {
            last_known_size = current_size;
            if (auto_scroll) {
                current_scroll_index = current_size - 1; // Следим за хвостом
            }
        }

        if (!filtered_lines.empty()) {
            // Отображаем все логи как обычный текст.
            for (size_t i = 0; i < current_size; ++i) {
                const auto& entry = filtered_lines[i];
                if (i == current_scroll_index && current_scroll_index != -1) {
                    // Оборачиваем каждую строку в TUI-компонент `text()`.
                    log_elements.push_back(text(entry.text) | get_ftxui_log_color(entry.level) | focus);
                } else {
                    log_elements.push_back(text(entry.text) | get_ftxui_log_color(entry.level));
                }
            }
        } else {
            log_elements.push_back(text("Нет логов, соответствующих фильтру...") | dim);
        }

    // 4. Оборачиваем ваш vbox в декораторы скролла
    return vbox(std::move(log_elements)) 
           | vscroll_indicator 
           | frame 
           | size(HEIGHT, LESS_THAN, 15) // Ограничиваем высоту, чтобы скролл работал
           | border;
    });

    // Оборачиваем log_viewer_renderer в CatchEvent
    auto interactive_log_viewer = CatchEvent(log_viewer_renderer, [&](Event event) {
        // 1. Проверяем, является ли событие действием мыши
        if (event.is_mouse()) {
            auto mouse_event = event.mouse(); // Получаем структуру Mouse

            // 2. Проверяем конкретную кнопку скролла
            if (mouse_event.button == Mouse::WheelUp) {
                auto_scroll = false;
                if (current_scroll_index > 0) current_scroll_index--;
                return true;
            }
            if (mouse_event.button == Mouse::WheelDown) {
                if (current_scroll_index < last_known_size - 1) {
                    current_scroll_index++;
                }
                if (current_scroll_index == last_known_size - 1) {
                    auto_scroll = true;
                }
                return true;
            }
        }

        // 3. Клавиатура проверяется стандартно через прямое сравнение:
        if (event == Event::ArrowUp) {
            auto_scroll = false;
            if (current_scroll_index > 0) current_scroll_index--;
            return true;
        }
        if (event == Event::ArrowDown) {
            if (current_scroll_index < last_known_size - 1) {
                current_scroll_index++;
            }
            if (current_scroll_index == last_known_size - 1) {
                auto_scroll = true;
            }
            return true;
        }
        if (event == Event::End) {
            auto_scroll = true;
            current_scroll_index = last_known_size - 1;
            return true;
        }

        return false;
    });

    auto logs_container = Container::Vertical({
        log_filter_selector_with_event,
        interactive_log_viewer,
        btn_back_logs,
    });

    auto interactive_log_viewer_renderer = Renderer(logs_container, [&] {
        // Возвращаем графический блок с логами.
        return vbox({
            text("=== СПИСОК ЛОГОВ ===") | bold | color(Color::Blue) | center,
            hbox({
                text(" Фильтр: ") | bold | center,
                log_filter_selector->Render()
            }),
            separator(),
            interactive_log_viewer->Render(),
            separator(),
            btn_back_logs->Render() | center,
            separator(),
            text(status_message) | color(Color::Green) | center,
        }) | border;
    });

    // --- ОБЪЕДИНЕНИЕ ЭКРАНОВ С ПОМОЩЬЮ ВКЛАДОК ---
    // Контейнер отслеживает переменную active_tab и отображает соответствующий Renderer.
    auto main_tabs = Container::Tab(
        {menu_renderer, devices_renderer, file_select_renderer, settings_renderer, interactive_log_viewer_renderer}, 
        &active_tab
    );

    // Запуск приложения
    screen.Loop(main_tabs);

    LOG_D("Приложение завершило работу.");
    return 0;
}

void InteractiveModeCommand::setup(CLI::App& parent)
{
    command_ = parent.add_subcommand(
        "interactive",
        "Interactive mode"
    );

    command_->add_flag(
        "-f,--fullscreen",
        fullscreen_,
        "Fullscreen interactive session"
    );
}

bool InteractiveModeCommand::selected() const
{
    return command_ != nullptr && *command_;
}

int InteractiveModeCommand::execute()
{
    Settings new_settings = *SettingsManager::instance().get();

    new_settings.interactive = true;
    
    SettingsManager::instance().update(
        std::move(new_settings)
    );

    LOG_D("Выбран интерактивный режим.");

    // Реальная логика status...

    interactive_interface(fullscreen_);

    return 0;
}
