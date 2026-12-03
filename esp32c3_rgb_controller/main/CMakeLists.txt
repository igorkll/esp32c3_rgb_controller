file(GLOB_RECURSE FILES "*.c")
file(GLOB_RECURSE TSGL_FILES "../TSGL/TSGL/*.c")

idf_component_register(
    SRCS
        ${FILES}
        ${TSGL_FILES}

    INCLUDE_DIRS
        "."
        "../TSGL/TSGL"
)

spiffs_create_partition_image(storage ../filesystem FLASH_IN_PROJECT)
