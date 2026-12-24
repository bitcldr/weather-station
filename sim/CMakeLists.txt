add_executable(sim main.cpp)
target_link_libraries(sim PRIVATE core)
target_compile_options(sim PRIVATE -Wall -Wextra -Werror)
