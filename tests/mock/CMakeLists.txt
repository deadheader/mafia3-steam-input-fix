# Stand-ins for Steam and the game, used only to exercise the plugin under Wine.
# They contain no Valve or game code.
add_library(mock_steamclient SHARED mock_steamclient.cpp)
set_target_properties(mock_steamclient PROPERTIES PREFIX "" OUTPUT_NAME steamclient64)

add_library(mock_steam_api SHARED mock_steam_api.cpp)
target_link_libraries(mock_steam_api PRIVATE mock_steamclient)
set_target_properties(mock_steam_api PROPERTIES PREFIX "" OUTPUT_NAME steam_api64)

# Goes into the test prefix's system32, not next to the mock game.
add_library(mock_d3d9 SHARED mock_d3d9.cpp)
set_target_properties(mock_d3d9 PROPERTIES PREFIX "" OUTPUT_NAME d3d9
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/system32")

add_executable(mock_host mock_host.cpp)
target_link_libraries(mock_host PRIVATE winmm mock_d3d9)
set_target_properties(mock_host PROPERTIES OUTPUT_NAME mafia3definitiveedition)
