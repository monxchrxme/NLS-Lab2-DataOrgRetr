#include "lab2/experiments.hpp"
#include "lab2/gui_integer.hpp"
#include "lab2/product_storage.hpp"

#define GL_SILENCE_DEPRECATION
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

constexpr char field_names[] = "ID\0Название\0Цена\0Количество\0Название + цена\0";

struct GuiState {
    ProductCatalog catalog;
    GuiInteger id{"1", 1};
    char product_name[256] = "Кабель";
    GuiInteger price{"100"};
    GuiInteger quantity{"0"};
    GuiInteger count{"1000", 0, 5000};
    GuiInteger min_price{"0"};
    GuiInteger max_price{"100000"};
    GuiInteger min_quantity{"0"};
    GuiInteger max_quantity{"100"};
    GuiInteger seed{"42"};
    int index_field = 0;
    int index_kind = 0;
    std::optional<DynamicArray<IndexEntry>> index_rows;
    int field = 2;
    int kind = 0;
    int algorithm = 0;
    char search_name[256] = "Кабель";
    GuiInteger low{"100"};
    GuiInteger high{"1000"};
    bool verify = true;
    bool searched = false;
    std::optional<bool> verified;
    double search_us = 0;
    SearchResult result;
    int batch = 32;
    int repetitions = 5;
    DynamicArray<Measurement> comparisons;
    int split_mode = 0;
    GuiInteger split_left{"2", 1, 1000};
    GuiInteger split_right{"3", 1, 1000};
    char storage_path[1024] = LAB2_RESULTS_DIR "/v2/catalog.products";
    char csv_path[1024] = LAB2_RESULTS_DIR "/v2/gui_comparison.csv";
    std::string error;
    std::string notice;

    void clear_feedback() {
        error.clear();
        notice.clear();
    }

    void invalidate_results() {
        clear_feedback();
        result = {};
        searched = false;
        verified.reset();
        comparisons.clear();
    }

    void catalog_changed() {
        invalidate_results();
        index_rows.reset();
    }
};

enum class ProductTable { catalog, index, result };

void show_index_key(const QueryValue& key) {
    if (const auto* number = std::get_if<int>(&key)) ImGui::Text("%d", *number);
    else if (const auto* name = std::get_if<std::string>(&key)) ImGui::TextUnformatted(name->c_str());
    else {
        const auto& composite = std::get<NamePrice>(key);
        ImGui::Text("%s, %d ₽", composite.name.c_str(), composite.price);
    }
}

void show_products(const GuiState& state, ProductTable table) {
    const bool index = table == ProductTable::index;
    const bool tree = index && state.index_kind == static_cast<int>(IndexKind::tree);
    const bool result = table == ProductTable::result;
    const auto size = index ? state.index_rows->size() : result ? state.result.positions.size() : state.catalog.size();
    if (size == 0) {
        ImGui::TextDisabled(index ? "Индекс пуст." : result ? "Ничего не найдено" : "Каталог пуст. Добавьте или сгенерируйте товары.");
        return;
    }
    const auto height = std::max(100.0f, ImGui::GetContentRegionAvail().y - 8);
    const char* id = index ? "index_table" : result ? "result_table" : "catalog_table";
    if (ImGui::BeginTable(id, tree ? 7 : index ? 6 : 4,
                         ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                         ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable, ImVec2(0, height))) {
        if (index) {
            ImGui::TableSetupColumn("Ключ", ImGuiTableColumnFlags_WidthStretch, 1.2f);
            if (tree) ImGui::TableSetupColumn("В узле", ImGuiTableColumnFlags_WidthFixed, 80);
            ImGui::TableSetupColumn("Позиция", ImGuiTableColumnFlags_WidthFixed, 90);
        }
        ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 110);
        ImGui::TableSetupColumn("Название", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Цена, ₽", ImGuiTableColumnFlags_WidthFixed, 140);
        ImGui::TableSetupColumn("Количество", ImGuiTableColumnFlags_WidthFixed, 130);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(size));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const auto i = static_cast<std::size_t>(row);
                auto position = result ? state.result.positions[i] : i;
                ImGui::TableNextRow();
                if (index) {
                    const auto& entry = (*state.index_rows)[i];
                    position = entry.position;
                    ImGui::TableNextColumn(); show_index_key(entry.key);
                    if (ImGui::IsItemHovered()) {
                        ImGui::BeginTooltip();
                        show_index_key(entry.key);
                        ImGui::EndTooltip();
                    }
                    if (tree) { ImGui::TableNextColumn(); ImGui::Text("%zu", entry.group_size); }
                    ImGui::TableNextColumn(); ImGui::Text("%zu", position);
                }
                const auto& product = state.catalog.products()[position];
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
    state.clear_feedback();
    action(); // Expected user failures are checked locally; critical exceptions reach main()
}

void input_error(const char* message) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, .45f, .45f, 1));
    ImGui::TextWrapped("%s", message);
    ImGui::PopStyleColor();
}

std::optional<int> input_integer(const char* label, GuiInteger& input, bool& changed, float width = 190) {
    ImGui::PushID(label);
    const auto button = ImGui::GetFrameHeight();
    const auto gap = ImGui::GetStyle().ItemInnerSpacing.x;
    ImGui::SetNextItemWidth(width - 2 * (button + gap));
    changed |= ImGui::InputText("##number", &input.text, ImGuiInputTextFlags_AutoSelectAll);
    auto value = input.value();
    const int step = ImGui::GetIO().KeyCtrl ? 100 : 1;
    const auto step_button = [&](const char* sign, int delta, int limit) {
        ImGui::SameLine(0, gap);
        ImGui::BeginDisabled(!value || *value == limit);
        if (ImGui::Button(sign, ImVec2(button, button)) && input.step(delta)) {
            changed = true;
            value = input.value();
        }
        ImGui::EndDisabled();
    };
    ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
    step_button("-", -step, input.minimum);
    step_button("+", step, input.maximum);
    ImGui::PopItemFlag();
    ImGui::PopID();
    ImGui::SameLine(0, gap);
    ImGui::TextUnformatted(label);
    if (!value) {
        ImGui::TextColored(ImVec4(1, .45f, .45f, 1), "Целое число от %d до %d", input.minimum, input.maximum);
    }
    return value;
}

void catalog_tab(GuiState& state) {
    if (ImGui::BeginTable("catalog_layout", 2, ImGuiTableFlags_Resizable)) {
        ImGui::TableSetupColumn("controls", ImGuiTableColumnFlags_WidthFixed, 320);
        ImGui::TableSetupColumn("data", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::BeginChild("catalog_controls", ImVec2(0, std::max(100.0f, ImGui::GetContentRegionAvail().y - 8)));
        ImGui::SeparatorText("Новый товар");
        bool changed = false;
        const auto id = input_integer("ID", state.id, changed);
        ImGui::SetNextItemWidth(190);
        changed |= ImGui::InputText("Название", state.product_name, sizeof(state.product_name));
        if (!state.product_name[0]) input_error("Введите название товара.");
        const auto price = input_integer("Цена, ₽", state.price, changed);
        const auto quantity = input_integer("Остаток", state.quantity, changed);
        if (changed) state.clear_feedback();
        ImGui::BeginDisabled(!id || !price || !quantity || !state.product_name[0]);
        if (ImGui::Button("Добавить товар", ImVec2(-1, 0))) gui_action(state, [&] {
            auto product = Product::create(*id, state.product_name, *price, *quantity);
            if (!gui_accept(state, product, "Товар")) return;
            if (!gui_accept(state, state.catalog.add(std::move(*product)), "Добавление")) return;
            state.catalog_changed();
            state.notice = "Товар добавлен";
            state.id.step(1);
        });
        ImGui::EndDisabled();
        ImGui::Spacing();
        ImGui::SeparatorText("Генерация");
        changed = false;
        const auto count = input_integer("Записей", state.count, changed);
        const auto min_price = input_integer("Цена от", state.min_price, changed);
        const auto max_price = input_integer("Цена до", state.max_price, changed);
        const bool valid_prices = min_price && max_price && *min_price <= *max_price;
        if (min_price && max_price && !valid_prices) input_error("Цена «от» больше цены «до».");
        const auto min_quantity = input_integer("Остаток от", state.min_quantity, changed);
        const auto max_quantity = input_integer("Остаток до", state.max_quantity, changed);
        const bool valid_quantities = min_quantity && max_quantity && *min_quantity <= *max_quantity;
        if (min_quantity && max_quantity && !valid_quantities) input_error("Остаток «от» больше остатка «до».");
        const auto seed = input_integer("Seed", state.seed, changed);
        if (changed) state.clear_feedback();
        ImGui::TextDisabled("Генерация заменяет весь каталог.");
        ImGui::BeginDisabled(!count || !valid_prices || !valid_quantities || !seed);
        if (ImGui::Button("Сгенерировать", ImVec2(-1, 0))) gui_action(state, [&] {
            const auto generated = state.catalog.generate({static_cast<std::size_t>(*count), *min_price, *max_price,
                                    *min_quantity, *max_quantity, static_cast<std::uint32_t>(*seed)});
            if (!gui_accept(state, generated, "Генерация")) return;
            state.catalog_changed();
            state.notice = "Создан воспроизводимый набор товаров";
        });
        ImGui::EndDisabled();
        ImGui::Spacing();
        ImGui::SeparatorText("Индексы");
        ImGui::BeginDisabled(state.catalog.size() > 5000);
        if (ImGui::Button("Построить индексы", ImVec2(-1, 0))) gui_action(state, [&] {
            state.catalog.rebuild_indexes();
            state.index_rows.reset();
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
            state.catalog_changed();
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
            state.catalog_changed();
            state.notice = "Каталог загружен. Постройте индексы заново";
        });
        ImGui::EndChild();
        ImGui::TableNextColumn();
        show_products(state, ProductTable::catalog);
        ImGui::EndTable();
    }
}

void indexes_tab(GuiState& state) {
    if (state.catalog.index_state() != IndexState::current) {
        ImGui::TextDisabled(state.catalog.index_state() == IndexState::stale
            ? "Каталог изменился. Перестройте индексы на вкладке «Каталог»."
            : "Постройте индексы на вкладке «Каталог».");
        return;
    }
    ImGui::SetNextItemWidth(270);
    bool changed = ImGui::Combo("Тип индекса", &state.index_kind, "Дерево (BST)\0Отсортированный (Sorted)\0");
    ImGui::SameLine(450);
    ImGui::SetNextItemWidth(240);
    changed |= ImGui::Combo("Атрибут", &state.index_field, field_names);
    const auto kind = static_cast<IndexKind>(state.index_kind);
    if (changed || !state.index_rows) {
        auto rows = state.catalog.index_entries(static_cast<SearchField>(state.index_field), kind);
        if (!gui_accept(state, rows, "Просмотр индекса")) return;
        state.index_rows = std::move(*rows);
    }
    ImGui::TextDisabled("Позиции в каталоге отсчитываются от 0. %s", kind == IndexKind::tree
        ? "«В узле» показывает число товаров с этим ключом."
        : "Каждая запись связывает ключ с одной позицией.");
    ImGui::PushID(state.index_kind);
    ImGui::PushID(state.index_field);
    show_products(state, ProductTable::index);
    ImGui::PopID();
    ImGui::PopID();
}

std::optional<SearchQuery> query_controls(GuiState& state) {
    bool changed = false;
    ImGui::SetNextItemWidth(240);
    changed |= ImGui::Combo("Атрибут", &state.field, field_names);
    const auto field = static_cast<SearchField>(state.field);
    const bool allow_range = field != SearchField::id && field != SearchField::name;
    if (!allow_range && state.kind != 0) { state.kind = 0; changed = true; }
    ImGui::SetNextItemWidth(240);
    if (allow_range) changed |= ImGui::Combo("Запрос", &state.kind, "Точный\0Диапазон [от, до]\0");
    else ImGui::TextDisabled("Для этого атрибута доступен точный поиск");
    const bool needs_name = field == SearchField::name || field == SearchField::name_price;
    if (needs_name) {
        ImGui::SetNextItemWidth(320);
        changed |= ImGui::InputText("Название товара", state.search_name, sizeof(state.search_name));
        if (!state.search_name[0]) input_error("Введите название товара.");
    }
    std::optional<int> low, high;
    if (field != SearchField::name) {
        state.low.minimum = field == SearchField::id ? 1 : 0;
        low = input_integer(state.kind == 0 ? "Значение" : "От (включительно)", state.low, changed, 240);
        if (state.kind == 1) high = input_integer("До (включительно)", state.high, changed, 240);
    }
    if (changed) state.invalidate_results();
    if (needs_name && !state.search_name[0]) return std::nullopt;
    if (field == SearchField::name) return SearchQuery::exact(field, std::string(state.search_name));
    if (!low || (state.kind == 1 && !high)) return std::nullopt;
    if (high && *high < *low) {
        input_error("Верхняя граница меньше нижней.");
        return std::nullopt;
    }
    const auto key = [&](int value) -> QueryValue {
        if (field == SearchField::name_price) return NamePrice{state.search_name, value};
        return value;
    };
    return high ? SearchQuery::range(field, key(*low), key(*high)) : SearchQuery::exact(field, key(*low));
}

std::optional<SplitPolicy> custom_ratio_controls(GuiState& state) {
    bool changed = false;
    const auto left = input_integer("Пропорция: левая часть", state.split_left, changed, 220);
    const auto right = input_integer("Пропорция: правая часть", state.split_right, changed, 220);
    ImGui::TextDisabled("От 1 до 1000. Например, 2:3 — проверка на 40%% интервала.");
    if (changed) state.invalidate_results();
    if (!left || !right) return std::nullopt;
    return SplitPolicy{SplitMode::custom, *left, *right};
}

void search_tab(GuiState& state) {
    ImGui::SeparatorText("Параметры запроса");
    const auto query = query_controls(state);
    std::optional<SplitPolicy> policy = SplitPolicy{};
    ImGui::SetNextItemWidth(240);
    if (ImGui::Combo("Алгоритм", &state.algorithm, "Linear\0Tree (BST)\0Binary\0")) state.invalidate_results();
    if (state.algorithm == 2) {
        ImGui::SetNextItemWidth(300);
        if (ImGui::Combo("Деление", &state.split_mode, "Пополам\0Золотое сечение\0Пользовательская пропорция\0")) state.invalidate_results();
        policy->mode = static_cast<SplitMode>(state.split_mode);
        if (policy->mode == SplitMode::custom) policy = custom_ratio_controls(state);
    }
    if (ImGui::Checkbox("Сверить с линейным поиском", &state.verify)) state.invalidate_results();
    const bool available = state.algorithm == 0 || state.catalog.index_state() == IndexState::current;
    ImGui::BeginDisabled(!available || !query || !policy);
    if (ImGui::Button("Найти", ImVec2(180, 36))) gui_action(state, [&] {
        state.searched = false;
        state.result = {};
        state.verified.reset();
        const auto start = std::chrono::steady_clock::now();
        auto result = state.catalog.search(*query, static_cast<SearchAlgorithm>(state.algorithm), *policy);
        const auto finish = std::chrono::steady_clock::now();
        if (!gui_accept(state, result, "Поиск")) return;
        state.search_us = std::chrono::duration<double, std::micro>(finish - start).count();
        if (state.verify) {
            const auto reference = state.catalog.search(*query, SearchAlgorithm::linear);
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
        show_products(state, ProductTable::result);
    } else ImGui::TextDisabled("Введите запрос и нажмите «Найти».");
}

void comparison_tab(GuiState& state) {
    ImGui::SeparatorText("Один запрос · пять конфигураций");
    const auto query = query_controls(state);
    const auto policy = custom_ratio_controls(state);
    constexpr auto slider_flags = ImGuiSliderFlags_NoInput | ImGuiSliderFlags_AlwaysClamp;
    ImGui::SetNextItemWidth(240);
    if (ImGui::SliderInt("Запросов в серии", &state.batch, 8, 128, "%d", slider_flags)) state.comparisons.clear();
    ImGui::SetNextItemWidth(240);
    if (ImGui::SliderInt("Повторений", &state.repetitions, 3, 11, "%d", slider_flags)) state.comparisons.clear();
    ImGui::TextWrapped("Сравнение использует текущий каталог и одинаковый запрос. Поиск: медиана серий, нс/запрос. Построение: последнее перестроение всех пяти индексов, мс.");
    const bool available = state.catalog.index_state() == IndexState::current && state.catalog.size() <= 5000;
    ImGui::BeginDisabled(!available || !query || !policy);
    if (ImGui::Button("Сравнить алгоритмы", ImVec2(240, 36))) gui_action(state, [&] {
        state.comparisons.clear();
        auto measurements = compare_catalog(state.catalog, *query, static_cast<std::size_t>(state.batch), state.repetitions, *policy);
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
        if (ImGui::BeginTabItem("Индексы")) { indexes_tab(state); ImGui::EndTabItem(); }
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
