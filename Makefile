NAME := webserv

CXX = c++
CXXFLAGS = -Wall -Wextra -Werror -std=c++11
INCLUDE = -Iinclude

SRC := $(shell find src -type f -name '*.cpp')
OBJ := $(SRC:.cpp=.o)

TEST_DIR := test_files
TEST_BIN_DIR := tests/bin
TEST_HEADERS := $(TEST_DIR)/TestRunner.hpp $(wildcard include/*.hpp)

UNIT_ROUTING_UTIL_BIN := $(TEST_BIN_DIR)/test_routing_utils
UNIT_URI_UTIL_BIN := $(TEST_BIN_DIR)/test_uri_utils
UNIT_REQUEST_PARSER_BIN := $(TEST_BIN_DIR)/test_request_parser

COMPO_ROUTING_BIN := $(TEST_BIN_DIR)/test_component_routing
COMPONENT_BODY_LIMITS_BIN := $(TEST_BIN_DIR)/test_body_limits

UNIT_ROUTING_UTIL_SRC := \
	$(TEST_DIR)/test_routing_utils.cpp \
	src/RoutingUtils.cpp

UNIT_URI_UTIL_SRC := \
	$(TEST_DIR)/test_uri_utils.cpp \
	src/UriUtils.cpp \
	src/Http.cpp

UNIT_REQUEST_PARSER_SRC := \
	$(TEST_DIR)/test_request_parser.cpp \
	src/RequestParser.cpp \
	src/UriUtils.cpp \
	src/Http.cpp \
	src/Utils.cpp \
	src/Logger.cpp

COMPONENT_ROUTING_SRC := \
	$(TEST_DIR)/test_component_routing/test_routing.cpp \
	src/ClientRouting.cpp \
	src/Client.cpp \
	src/Http.cpp \
	src/CGI.cpp \
	src/Utils.cpp \
	src/RequestParser.cpp \
	src/RoutingUtils.cpp \
	src/ResponseBuilder.cpp \
	src/Logger.cpp \
	src/UriUtils.cpp

COMPONENT_BODY_LIMITS_SRC := \
	$(TEST_DIR)/test_body_limits.cpp \
	$(filter-out src/main.cpp,$(SRC))

## ---- Build ---- ##

COMPO_TEST_BIN := \
	$(COMPO_ROUTING_BIN)

## ---- Targets ---- ##
all: $(NAME)

$(NAME): $(OBJ)
	$(CXX) $(CXXFLAGS) $(OBJ) -o $@

%.o: %.cpp $(wildcard include/*.hpp)
	$(CXX) $(CXXFLAGS) $(INCLUDE) -c $< -o $@

## ---- Test binaries ---- ##

$(TEST_BIN_DIR):
	mkdir -p $@

$(UNIT_REQUEST_PARSER_BIN): \
		$(TEST_DIR)/test_request_parser.cpp \
		$(TEST_DIR)/TestRunner.hpp \
		src/RequestParser.cpp \
		src/UriUtils.cpp \
		src/Http.cpp \
		src/Utils.cpp
	mkdir -p $(TEST_BIN_DIR)
	$(CXX) $(INCLUDE) $(CXXFLAGS) $(TEST_DIR)/test_request_parser.cpp src/RequestParser.cpp src/UriUtils.cpp src/Http.cpp src/Utils.cpp -o $@

$(COMPO_ROUTING_BIN): \
		$(TEST_DIR)/test_component_routing/test_routing.cpp \
		$(TEST_DIR)/TestRunner.hpp \
		src/ClientRouting.cpp \
		src/Client.cpp \
		src/RequestParser.cpp \
		src/RoutingUtils.cpp \
		src/ResponseBuilder.cpp \
		src/Logger.cpp \
		src/UriUtils.cpp \
		src/Utils.cpp \
		src/CGI.cpp \
		src/Http.cpp
	mkdir -p $(TEST_BIN_DIR)
	$(CXX) $(INCLUDE) $(CXXFLAGS) $(TEST_DIR)/test_component_routing/test_routing.cpp src/ClientRouting.cpp src/Client.cpp src/RequestParser.cpp src/RoutingUtils.cpp src/ResponseBuilder.cpp src/Logger.cpp src/UriUtils.cpp src/Utils.cpp src/CGI.cpp src/Http.cpp -o $@

$(UNIT_URI_UTIL_BIN): $(UNIT_URI_UTIL_SRC) $(TEST_HEADERS) | $(TEST_BIN_DIR)
	$(CXX) $(INCLUDE) $(CXXFLAGS) $(UNIT_URI_UTIL_SRC) -o $@

$(UNIT_REQUEST_PARSER_BIN): $(UNIT_REQUEST_PARSER_SRC) $(TEST_HEADERS) | $(TEST_BIN_DIR)
	$(CXX) $(INCLUDE) $(CXXFLAGS) $(UNIT_REQUEST_PARSER_SRC) -o $@

$(COMPONENT_ROUTING_BIN): $(COMPONENT_ROUTING_SRC) $(TEST_HEADERS) | $(TEST_BIN_DIR)
	$(CXX) $(INCLUDE) $(CXXFLAGS) $(COMPONENT_ROUTING_SRC) -o $@

$(COMPONENT_BODY_LIMITS_BIN): $(COMPONENT_BODY_LIMITS_SRC) $(TEST_HEADERS) | $(TEST_BIN_DIR)
	$(CXX) $(INCLUDE) $(CXXFLAGS) $(COMPONENT_BODY_LIMITS_SRC) -o $@

## ---- Run individual tests ---- ##

test-routing-utils: $(UNIT_ROUTING_UTIL_BIN)
	./$(UNIT_ROUTING_UTIL_BIN)

test-uri-utils: $(UNIT_URI_UTIL_BIN)
	./$(UNIT_URI_UTIL_BIN)

test-request-parser: $(UNIT_REQUEST_PARSER_BIN)
	./$(UNIT_REQUEST_PARSER_BIN)

test-component-routing: $(COMPO_ROUTING_BIN)
	./$(COMPO_ROUTING_BIN)
test-body-limits: $(COMPONENT_BODY_LIMITS_BIN)
	./$(COMPONENT_BODY_LIMITS_BIN) $(TEST_DIR)/fixtures/body_limits.conf

## ---- Run test groups ---- ##

test-unit: test-routing-utils test-uri-utils test-request-parser

test-component: test-component-routing test-body-limits

#### ADD OTHER LAYER OF TEST ####
test: test-unit test-component

clean-tests:
	rm -rf $(TEST_BIN_DIR)

clean: clean-tests
	rm -f $(OBJ)

fclean: clean
	rm -f $(NAME)

re: fclean
	$(MAKE) all

.PHONY: all clean fclean re test test-unit test-routing-utils test-uri-utils test-request-parser clean-tests test_component_routing test-body-limits
