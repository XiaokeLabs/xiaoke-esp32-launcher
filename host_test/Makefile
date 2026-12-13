ROOT := ..
BUILD := build

CXX ?= c++
CC ?= cc

INCLUDES := -Istubs -I$(ROOT)/components/cjson -I$(ROOT)/main/manifest -I$(ROOT)/main/i18n -I$(ROOT)/main/boards/common
COVERAGE := -O0 -g --coverage -DHOST_TEST $(INCLUDES)

CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic $(COVERAGE)
CFLAGS := -std=c11 -Wall -Wextra -Wpedantic $(COVERAGE)
# Upstream cJSON is not part of the coverage target.
CJSON_CFLAGS := -std=c11 -O1 -DCJSON_NESTING_LIMIT=32 -I$(ROOT)/components/cjson

.PHONY: all test clean

all: $(BUILD)/test_runner

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/cJSON.o: $(ROOT)/components/cjson/cJSON.c | $(BUILD)
	$(CC) $(CJSON_CFLAGS) -c $< -o $@

$(BUILD)/i18n_strings.o: $(ROOT)/main/i18n/i18n_strings.c $(ROOT)/main/i18n/i18n_strings.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/manifest_parser.o: $(ROOT)/main/manifest/manifest_parser.cpp $(ROOT)/main/manifest/manifest_parser.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_manifest_parser.o: test_manifest_parser.cpp test_harness.h $(ROOT)/main/app_manager/ReleaseVersion.hpp $(ROOT)/main/manifest/manifest_parser.h $(ROOT)/main/network/HttpRange.hpp $(ROOT)/main/network/HttpsRedirect.hpp $(ROOT)/main/network/QueryValue.hpp | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_i18n.o: test_i18n.cpp test_harness.h $(ROOT)/main/i18n/i18n_strings.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_pool_allocator.o: test_pool_allocator.cpp test_harness.h $(ROOT)/main/app_manager/PoolAllocator.hpp | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_runner.o: test_runner.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_board_navigation.o: test_board_navigation.cpp $(ROOT)/main/boards/common/sampled_navigation.hpp $(ROOT)/main/boards/common/primary_button_input.hpp $(ROOT)/main/boards/common/keyboard_navigation.hpp $(ROOT)/main/boards/folotoy/ai-passport/adc_keys.hpp $(ROOT)/main/boards/common/debounced_navigation.hpp $(ROOT)/main/boards/common/navigation_input.hpp $(ROOT)/main/ui/pointer_gestures.hpp $(ROOT)/main/ui/list_renderer.hpp $(ROOT)/components/esp_lcd_touch_cst3530/include/cst3530_frame.h $(ROOT)/components/esp_lcd_axs15231b/include/axs15231b_frame.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_board_navigation.o: $(ROOT)/main/ui/footer_marquee.hpp $(ROOT)/main/boards/common/text_metrics.hpp
$(BUILD)/test_board_navigation.o: $(ROOT)/main/ui/primary_click.hpp $(ROOT)/main/boards/common/primary_button_input.hpp

$(BUILD)/test_runner: $(BUILD)/cJSON.o $(BUILD)/i18n_strings.o $(BUILD)/manifest_parser.o \
		$(BUILD)/test_manifest_parser.o $(BUILD)/test_pool_allocator.o $(BUILD)/test_i18n.o $(BUILD)/test_board_navigation.o $(BUILD)/test_runner.o
	$(CXX) --coverage -o $@ $^

test: $(BUILD)/test_runner
	./$(BUILD)/test_runner

clean:
	rm -rf $(BUILD)
