#include "lab2/experiments.hpp"
#include "lab2/product_storage.hpp"

#define GL_SILENCE_DEPRECATION
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <optional>
#include <string>
#include <utility>

struct GuiState {
    ProductCatalog catalog;
    int id = 1;
    char product_name[256] = "Кабель";
    int price = 100;
    int quantity = 0;
    int count = 1000;
    int min_price = 0;
    int max_price = 100000;
    int min_quantity = 0;
    int max_quantity = 100;
    int seed = 42;
    int field = 2;
    int kind = 0;
    int algorithm = 0;
    char search_name[256] = "Кабель";
    int low = 100;
    int high = 1000;
    bool verify = true;
    bool searched = false;
    std::optional<bool> verified;
    double search_us = 0;
    SearchResult result;
    int batch = 32;
    int repetitions = 5;
    DynamicArray<Measurement> comparisons;
    int split_mode = 0;
    int split_left = 2;
    int split_right = 3;
    char storage_path[1024] = LAB2_RESULTS_DIR "/v2/catalog.products";
    char csv_path[1024] = LAB2_RESULTS_DIR "/v2/gui_comparison.csv";
    std::string error;
    std::string notice;

    void invalidate_results() {
        result = {};
        searched = false;
        verified.reset();
        comparisons.clear();
    }
};

void show_products(const ProductCatalog& catalog, const SearchResult* result, float height) {
    const auto size = result ? result->positions.size() : catalog.size();
    if (size == 0) {
        ImGui::TextDisabled(result ? "Ничего не найдено" : "Каталог пуст. Добавьте или сгенерируйте товары.");
        return;
    }
    if (ImGui::BeginTable(result ? "result_table" : "catalog_table", 4,
                         ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                         ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable, ImVec2(0, height))) {
        ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 80);
        ImGui::TableSetupColumn("Название", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Цена, ₽", ImGuiTableColumnFlags_WidthFixed, 140);
        ImGui::TableSetupColumn("Количество", ImGuiTableColumnFlags_WidthFixed, 130);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(size));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const auto position = result ? result->positions[static_cast<std::size_t>(row)] : static_cast<std::size_t>(row);
                const auto& product = catalog.products()[position];
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::Text("%d", product.id());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(product.name().c_str());
                ImGui::TableNextColumn(); ImGui::Text("%d", product.price());
                ImGui::TableNextColumn(); ImGui::Text("%d", product.quantity());
            }
        }
        ImGui::EndTable();
    }
}

template <typename T, typename Error>
bool gui_accept(GuiState& state, const std::expected<T, Error>& result, const char* operation) {
    if (result) return true;
    state.error = std::string(operation) + ": " + std::string(result.error().message) +
                  " (код " + std::to_string(result.error().code) + ")";
    state.notice.clear();
    return false;
}

template <typename Action>
void gui_action(GuiState& state, Action action) {
    state.error.clear();
    state.notice.clear();
    action(); // Expected user failures are checked locally; critical exceptions reach main()
}

void catalog_tab(GuiState& state) {
    if (ImGui::BeginTable("catalog_layout", 2, ImGuiTableFlags_Resizable)) {
        ImGui::TableSetupColumn("controls", ImGuiTableColumnFlags_WidthFixed, 320);
        ImGui::TableSetupColumn("data", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::BeginChild("catalog_controls", ImVec2(0, std::max(100.0f, ImGui::GetContentRegionAvail().y - 8)));
        ImGui::SeparatorText("Новый товар");
        ImGui::SetNextItemWidth(180); ImGui::InputInt("ID", &state.id);
        ImGui::InputText("Название", state.product_name, sizeof(state.product_name));
        ImGui::SetNextItemWidth(180); ImGui::InputInt("Цена, ₽", &state.price);
        ImGui::SetNextItemWidth(180); ImGui::InputInt("Остаток", &state.quantity);
        if (ImGui::Button("Добавить товар", ImVec2(-1, 0))) gui_action(state, [&] {
            auto product = Product::create(state.id, state.product_name, state.price, state.quantity);
            if (!gui_accept(state, product, "Товар")) return;
            if (!gui_accept(state, state.catalog.add(std::move(*product)), "Добавление")) return;
            state.invalidate_results();
            state.notice = "Товар добавлен";
            if (state.id < INT_MAX) ++state.id;
        });
        ImGui::Spacing();
        ImGui::SeparatorText("Генерация");
        ImGui::SetNextItemWidth(180); ImGui::InputInt("Записей", &state.count);
        ImGui::SetNextItemWidth(180); ImGui::InputInt("Цена от", &state.min_price);
        ImGui::SetNextItemWidth(180); ImGui::InputInt("Цена до", &state.max_price);
        ImGui::SetNextItemWidth(180); ImGui::InputInt("Остаток от", &state.min_quantity);
        ImGui::SetNextItemWidth(180); ImGui::InputInt("Остаток до", &state.max_quantity);
        ImGui::SetNextItemWidth(180); ImGui::InputInt("Seed", &state.seed);
        ImGui::TextDisabled("Генерация заменяет весь каталог.");
        if (ImGui::Button("Сгенерировать", ImVec2(-1, 0))) gui_action(state, [&] {
            if (state.count < 0 || state.count > 5000 || state.seed < 0) {
                state.error = "В интерактивной генерации допустимо 0–5000 записей и seed >= 0";
                return;
            }
            const auto generated = state.catalog.generate({static_cast<std::size_t>(state.count), state.min_price, state.max_price,
                                    state.min_quantity, state.max_quantity, static_cast<std::uint32_t>(state.seed)});
            if (!gui_accept(state, generated, "Генерация")) return;
            state.invalidate_results();
            state.notice = "Создан воспроизводимый набор товаров";
        });
        ImGui::Spacing();
        ImGui::SeparatorText("Индексы");
        ImGui::BeginDisabled(state.catalog.size() > 5000);
        if (ImGui::Button("Построить индексы", ImVec2(-1, 0))) gui_action(state, [&] {
            state.catalog.rebuild_indexes();
            state.comparisons.clear();
            state.notice = "Построены все 10 индексов";
        });
        ImGui::EndDisabled();
        if (state.catalog.size() > 5000) ImGui::TextWrapped("Для интерактивного построения нужно не более 5000 товаров. Загруженные данные сохранены полностью.");
        if (state.catalog.index_state() == IndexState::current) {
            const auto& times = state.catalog.build_times();
            ImGui::Text("BST: %.3f мс  |  Sorted: %.3f мс", times.tree_ms, times.sorted_ms);
        } else ImGui::TextDisabled("Времена построения неактуальны");
        if (ImGui::Button("Очистить каталог", ImVec2(-1, 0))) gui_action(state, [&] {
            state.catalog.clear();
            state.invalidate_results();
            state.notice = "Каталог очищен";
        });
        ImGui::Spacing();
        ImGui::SeparatorText("Файл каталога");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##storage_path", state.storage_path, sizeof(state.storage_path));
        if (ImGui::Button("Сохранить каталог", ImVec2(-1, 0))) gui_action(state, [&] {
            if (!gui_accept(state, save_products(state.storage_path, state.catalog.products()), "Сохранение")) return;
            state.notice = "Каталог сохранён";
        });
        if (ImGui::Button("Загрузить каталог", ImVec2(-1, 0))) gui_action(state, [&] {
            auto loaded = load_products(state.storage_path);
            if (!gui_accept(state, loaded, "Чтение файла")) return;
            if (!gui_accept(state, state.catalog.replace_products(std::move(*loaded)), "Каталог из файла")) return;
            state.invalidate_results();
            state.notice = "Каталог загружен. Постройте индексы заново";
        });
        ImGui::EndChild();
        ImGui::TableNextColumn();
        show_products(state.catalog, nullptr, std::max(100.0f, ImGui::GetContentRegionAvail().y - 8));
        ImGui::EndTable();
    }
}

SearchQuery current_query(const GuiState& state) {
    const auto field = static_cast<SearchField>(state.field);
    QueryValue low = state.low;
    QueryValue high = state.high;
    if (field == SearchField::name) low = std::string(state.search_name);
    if (field == SearchField::name_price) {
        low = NamePrice{state.search_name, state.low};
        high = NamePrice{state.search_name, state.high};
    }
    return state.kind == 0 ? SearchQuery::exact(field, std::move(low)) : SearchQuery::range(field, std::move(low), std::move(high));
}

void query_controls(GuiState& state) {
    bool changed = false;
    ImGui::SetNextItemWidth(240);
    changed |= ImGui::Combo("Атрибут", &state.field, "ID\0Название\0Цена\0Количество\0Название + цена\0");
    const bool allow_range = state.field >= 2;
    if (!allow_range && state.kind != 0) { state.kind = 0; changed = true; }
    ImGui::SetNextItemWidth(240);
    if (allow_range) changed |= ImGui::Combo("Запрос", &state.kind, "Точный\0Диапазон [от, до]\0");
    else ImGui::TextDisabled("Для этого атрибута доступен точный поиск");
    if (state.field == 1 || state.field == 4) {
        ImGui::SetNextItemWidth(320);
        changed |= ImGui::InputText("Название товара", state.search_name, sizeof(state.search_name));
    }
    if (state.field != 1) {
        ImGui::SetNextItemWidth(240);
        changed |= ImGui::InputInt(state.kind == 0 ? "Значение" : "От (включительно)", &state.low);
        if (state.kind == 1) {
            ImGui::SetNextItemWidth(240);
            changed |= ImGui::InputInt("До (включительно)", &state.high);
        }
    }
    if (changed) state.invalidate_results();
}

bool custom_ratio_controls(GuiState& state) {
    ImGui::SetNextItemWidth(220);
    bool changed = ImGui::InputInt("Пропорция: левая часть", &state.split_left);
    ImGui::SetNextItemWidth(220);
    changed |= ImGui::InputInt("Пропорция: правая часть", &state.split_right);
    ImGui::TextDisabled("От 1 до 1000. Например, 2:3 — проверка на 40%% интервала.");
    return changed;
}

void search_tab(GuiState& state) {
    ImGui::SeparatorText("Параметры запроса");
    query_controls(state);
    ImGui::SetNextItemWidth(240);
    if (ImGui::Combo("Алгоритм", &state.algorithm, "Linear\0Tree (BST)\0Binary\0")) state.invalidate_results();
    if (state.algorithm == 2) {
        ImGui::SetNextItemWidth(240);
        if (ImGui::Combo("Деление", &state.split_mode, "Пополам\0Золотое сечение\0Пользовательская пропорция\0")) state.invalidate_results();
        if (state.split_mode == 2 && custom_ratio_controls(state)) state.invalidate_results();
    }
    if (ImGui::Checkbox("Сверить с линейным поиском", &state.verify)) state.invalidate_results();
    const bool available = state.algorithm == 0 || state.catalog.index_state() == IndexState::current;
    ImGui::BeginDisabled(!available);
    if (ImGui::Button("Найти", ImVec2(180, 36))) gui_action(state, [&] {
        state.searched = false;
        state.result = {};
        state.verified.reset();
        const auto query = current_query(state);
        const SplitPolicy policy{static_cast<SplitMode>(state.split_mode), state.split_left, state.split_right};
        const auto start = std::chrono::steady_clock::now();
        auto result = state.catalog.search(query, static_cast<SearchAlgorithm>(state.algorithm), policy);
        const auto finish = std::chrono::steady_clock::now();
        if (!gui_accept(state, result, "Поиск")) return;
        state.search_us = std::chrono::duration<double, std::micro>(finish - start).count();
        if (state.verify) {
            const auto reference = state.catalog.search(query, SearchAlgorithm::linear);
            if (!gui_accept(state, reference, "Проверка")) return;
            state.verified = same_positions(*result, *reference);
            if (!*state.verified) state.error = "Результат не совпал с линейным эталоном";
        }
        state.result = std::move(*result);
        state.searched = true;
    });
    ImGui::EndDisabled();
    if (!available) ImGui::TextDisabled("Сначала постройте индексы на вкладке «Каталог».");
    ImGui::SeparatorText("Результаты");
    if (state.searched) {
        const char* verification = !state.verified ? "не выполнялась" : *state.verified ? "совпало" : "НЕ СОВПАЛО";
        ImGui::Text("Совпадений: %zu  |  Время: %.3f мкс  |  Проверка: %s", state.result.positions.size(), state.search_us, verification);
        ImGui::TextDisabled("Одиночное время ориентировочное. Для измерения серий используйте «Сравнение».");
        show_products(state.catalog, &state.result, std::max(100.0f, ImGui::GetContentRegionAvail().y - 6));
    } else ImGui::TextDisabled("Введите запрос и нажмите «Найти».");
}

void comparison_tab(GuiState& state) {
    ImGui::SeparatorText("Один запрос · пять конфигураций");
    query_controls(state);
    if (custom_ratio_controls(state)) state.invalidate_results();
    ImGui::SetNextItemWidth(240);
    if (ImGui::SliderInt("Запросов в серии", &state.batch, 8, 128)) state.comparisons.clear();
    ImGui::SetNextItemWidth(240);
    if (ImGui::SliderInt("Повторений", &state.repetitions, 3, 11)) state.comparisons.clear();
    ImGui::TextWrapped("Сравнение использует текущий каталог и одинаковый запрос. Поиск: медиана серий, нс/запрос. Построение: последнее перестроение всех пяти индексов, мс.");
    const bool available = state.catalog.index_state() == IndexState::current && state.catalog.size() <= 5000;
    ImGui::BeginDisabled(!available);
    if (ImGui::Button("Сравнить алгоритмы", ImVec2(240, 36))) gui_action(state, [&] {
        state.comparisons.clear();
        auto measurements = compare_catalog(state.catalog, current_query(state), static_cast<std::size_t>(state.batch), state.repetitions,
                                            {SplitMode::custom, state.split_left, state.split_right});
        if (!gui_accept(state, measurements, "Сравнение")) return;
        state.comparisons = std::move(*measurements);
        state.notice = "Все пять конфигураций совпали с линейным эталоном";
    });
    ImGui::EndDisabled();
    if (!available) ImGui::TextDisabled("Нужны актуальные индексы и не более 5000 товаров.");
    ImGui::TextDisabled("Массовые эксперименты: отдельная программа lab2_benchmark (Release).");
    if (!state.comparisons.empty()) {
        ImGui::SeparatorText("Измерения");
        if (ImGui::BeginTable("comparison", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("Алгоритм"); ImGui::TableSetupColumn("Поиск, нс/запрос");
            ImGui::TableSetupColumn("Построение, мс"); ImGui::TableSetupColumn("Сверка");
            ImGui::TableHeadersRow();
            for (const auto& row : state.comparisons) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (row.split_mode == SplitMode::custom) ImGui::Text("%s %d:%d", row.algorithm.c_str(), *row.split_left, *row.split_right);
                else ImGui::TextUnformatted(row.algorithm.c_str());
                ImGui::TableNextColumn(); if (row.metric == "search") ImGui::Text("%.2f", row.median_ns); else ImGui::TextUnformatted("—");
                ImGui::TableNextColumn(); if (row.metric == "build") ImGui::Text("%.3f", row.median_ns / 1e6); else ImGui::TextUnformatted("—");
                ImGui::TableNextColumn(); ImGui::TextUnformatted(row.verified ? "OK" : "Ошибка");
            }
            ImGui::EndTable();
        }
        ImGui::SetNextItemWidth(400); ImGui::InputText("Файл CSV", state.csv_path, sizeof(state.csv_path));
        if (ImGui::Button("Экспортировать CSV")) gui_action(state, [&] {
            if (!gui_accept(state, export_csv(state.csv_path, state.comparisons), "Экспорт CSV")) return;
            state.notice = "CSV сохранён: " + std::string(state.csv_path);
        });
    }
}

void draw_gui(GuiState& state) {
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::Begin("Каталог товаров", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextColored(ImVec4(.40f, .78f, .98f, 1), "КАТАЛОГ ТОВАРОВ");
    ImGui::SameLine(); ImGui::TextDisabled("  ЛР №2 · Организация и поиск данных");
    ImGui::Text("Записей: %zu", state.catalog.size());
    ImGui::SameLine(180);
    const auto index_state = state.catalog.index_state();
    ImGui::TextColored(index_state == IndexState::current ? ImVec4(.4f, .85f, .65f, 1) : ImVec4(1, .72f, .35f, 1),
                       "%s", index_state == IndexState::current ? "Индексы актуальны" :
                             index_state == IndexState::stale ? "Индексы устарели" : "Индексы не построены");
    if (!state.error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, .45f, .45f, 1));
        ImGui::TextWrapped("%s", state.error.c_str());
        ImGui::PopStyleColor();
    } else if (!state.notice.empty()) ImGui::TextWrapped("%s", state.notice.c_str());
    else ImGui::TextDisabled("Linear · BST · Binary Half / Golden / Custom");
    if (ImGui::BeginTabBar("main_tabs")) {
        if (ImGui::BeginTabItem("Каталог")) { catalog_tab(state); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Поиск")) { search_tab(state); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Сравнение")) { comparison_tab(state); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

struct GlfwSession {
    GlfwSession() {
        glfwSetErrorCallback([](int code, const char* text) { std::cerr << "GLFW " << code << ": " << text << '\n'; });
        if (!glfwInit()) throw std::runtime_error("Cannot initialize GLFW");
    }
    ~GlfwSession() { glfwTerminate(); }
};

struct ImGuiSession {
    bool glfw_ready = false;
    bool opengl_ready = false;
    ImGuiSession() { IMGUI_CHECKVERSION(); ImGui::CreateContext(); }
    ~ImGuiSession() {
        if (opengl_ready) ImGui_ImplOpenGL3_Shutdown();
        if (glfw_ready) ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
    }
};

std::string font_path() {
    if (const char* custom = std::getenv("LAB2_FONT")) {
        if (std::filesystem::is_regular_file(custom)) return custom;
        throw std::runtime_error("LAB2_FONT does not point to a readable font");
    }
    for (const char* path : {"/System/Library/Fonts/SFNS.ttf",
                             "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
                             "/System/Library/Fonts/Supplemental/Arial.ttf",
                             "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                             "C:/Windows/Fonts/arial.ttf"})
        if (std::filesystem::is_regular_file(path)) return path;
    throw std::runtime_error("Cyrillic font not found. Set LAB2_FONT to a Unicode TTF font");
}

int run_gui_app() {
    GlfwSession glfw;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
#ifdef __APPLE__
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    const char* glsl = "#version 150";
#else
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    const char* glsl = "#version 330";
#endif
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    std::unique_ptr<GLFWwindow, decltype(&glfwDestroyWindow)> window(
        glfwCreateWindow(1280, 860, "Product catalog | Lab 2", nullptr, nullptr), glfwDestroyWindow);
    if (!window) throw std::runtime_error("Cannot create OpenGL window");
    glfwSetWindowSizeLimits(window.get(), 1024, 760, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwMakeContextCurrent(window.get());
    glfwSwapInterval(1);
    ImGuiSession imgui;
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    float scale_x = 1;
    float scale_y = 1;
    glfwGetWindowContentScale(window.get(), &scale_x, &scale_y);
    const auto scale = std::max(1.0f, std::max(scale_x, scale_y));
    // Rasterize at framebuffer density but keep UI dimensions in window points.
    const auto font = font_path();
    static const ImWchar ranges[] = {0x0020, 0x00ff, 0x0400, 0x052f, 0x2000, 0x206f, 0x20bd, 0x20bd, 0x2116, 0x2116, 0};
    if (!io.Fonts->AddFontFromFileTTF(font.c_str(), 18.0f * scale, nullptr, ranges))
        throw std::runtime_error("Cannot load Cyrillic font");
    io.FontGlobalScale = 1.0f / scale;
    ImGui::StyleColorsDark();
    auto& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(20, 16);
    style.FramePadding = ImVec2(10, 6);
    style.ItemSpacing = ImVec2(12, 9);
    style.FrameRounding = 5;
    style.GrabRounding = 5;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(.07f, .085f, .11f, 1);
    style.Colors[ImGuiCol_Header] = ImVec4(.13f, .25f, .34f, 1);
    imgui.glfw_ready = ImGui_ImplGlfw_InitForOpenGL(window.get(), true);
    if (!imgui.glfw_ready) throw std::runtime_error("Cannot initialize ImGui GLFW backend");
    imgui.opengl_ready = ImGui_ImplOpenGL3_Init(glsl);
    if (!imgui.opengl_ready) throw std::runtime_error("Cannot initialize ImGui OpenGL backend");
    GuiState state;
    const char* smoke = std::getenv("LAB2_SMOKE_FRAMES");
    const int smoke_frames = smoke ? std::max(1, std::atoi(smoke)) : 0;
    int frame = 0;
    while (!glfwWindowShouldClose(window.get())) {
        glfwPollEvents();
        if (glfwGetWindowAttrib(window.get(), GLFW_ICONIFIED)) {
            glfwWaitEventsTimeout(.1);
            continue;
        }
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        draw_gui(state);
        ImGui::Render();
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window.get(), &width, &height);
        glViewport(0, 0, width, height);
        glClearColor(.07f, .085f, .11f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window.get());
        if (smoke_frames > 0 && ++frame >= smoke_frames) glfwSetWindowShouldClose(window.get(), GLFW_TRUE);
    }
    return 0;
}
