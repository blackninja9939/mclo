find_package( benchmark REQUIRED )

add_executable( benchmarks
	"string_benchmarks.cpp"
	"bitset_benchmark.cpp"
	"enum_range_benchmarks.cpp"
	"enum_bi_map_benchmarks.cpp"
	"slot_map_benchmarks.cpp"
	"bit_benchmarks.cpp"
	"math_benchmarks.cpp"
	"packed_int_vector_benchmarks.cpp"
	"packed_int_array_benchmarks.cpp"
	"radix_sort_benchmarks.cpp"
	"random_generator_benchmarks.cpp"
	"graph_benchmarks.cpp"
)

target_link_libraries( benchmarks PRIVATE benchmark::benchmark benchmark::benchmark_main mclo mclo_compile_options )
