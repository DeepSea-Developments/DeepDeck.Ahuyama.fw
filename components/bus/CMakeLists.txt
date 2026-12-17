idf_component_register(SRC_DIRS "." 
						REQUIRES driver
                        INCLUDE_DIRS "include" )
if(DEEPDECK_BENCH)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE DD_BENCH_USB=1)
endif()
