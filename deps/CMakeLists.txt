add_library(taiga-deps STATIC)

target_link_libraries(taiga-deps
	anime-relations
	anisthesia
	anitomy
	nstd
	semaver
	taiga-config
	utf8proc
)

add_subdirectory(anime-relations)
add_subdirectory(anisthesia)
add_subdirectory(anitomy)
add_subdirectory(nstd)
add_subdirectory(semaver)
# Statically linked into Taiga, so there is nothing to install
set(UTF8PROC_INSTALL OFF CACHE BOOL "Enable installation of utf8proc" FORCE)
add_subdirectory(utf8proc)
