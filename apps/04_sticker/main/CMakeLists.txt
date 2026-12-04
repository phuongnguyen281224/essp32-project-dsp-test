idf_component_register(SRCS "main.c" "sticker.c" INCLUDE_DIRS "."
                       PRIV_REQUIRES board esp_timer)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2) # vẽ từng điểm ảnh nên cần tối ưu tốc độ
