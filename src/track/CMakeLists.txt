add_library(taiga-track STATIC)

target_sources(taiga-track PRIVATE
	episode.cpp
	episode.hpp
	media.cpp
	media.hpp
	media_platform.hpp
	media_player.cpp
	media_player.hpp
	play.cpp
	play.hpp
	recognition.cpp
	recognition.hpp
	recognition_cache.cpp
	recognition_cache.hpp
	recognition_index.cpp
	recognition_index.hpp
	recognition_normalize.cpp
	recognition_normalize.hpp
	recognition_path.cpp
	recognition_path.hpp
	recognition_relations.cpp
	recognition_relations.hpp
	recognition_validate.cpp
	recognition_validate.hpp
	scanner.cpp
	scanner.hpp
	settings.cpp
	settings.hpp
	torrent.cpp
	torrent.hpp
	torrent_client.cpp
	torrent_client.hpp
	torrent_feed.cpp
	torrent_feed.hpp
	torrent_history.cpp
	torrent_history.hpp
	update_decision.cpp
	update_decision.hpp
	update_session.cpp
	update_session.hpp
	update_state.hpp
	update_trigger.hpp
)

if (CMAKE_SYSTEM_NAME STREQUAL "Windows")
	target_sources(taiga-track PRIVATE media_platform_windows.cpp)
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
	target_sources(taiga-track PRIVATE media_platform_linux.cpp)
	target_link_libraries(taiga-track PRIVATE Qt6::DBus)
else()
	target_sources(taiga-track PRIVATE media_platform_other.cpp)
endif()

target_link_libraries(taiga-track PUBLIC
	Qt6::Core
	Qt6::Gui
	taiga-base
	taiga-config
	taiga-core
	taiga-deps
	taiga-media
	taiga-sync
)
