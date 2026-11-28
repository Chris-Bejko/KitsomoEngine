cmake_minimum_required(VERSION 3.20)
project(ECSEngine)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ECSEngine_ENABLE_RUNTIME "Enable SFML-dependent engine runtime targets" ON)
option(ECSEngine_COMPILE_ALL_FOR_COVERAGE "Compile all engine source files into a coverage-only object target" OFF)

# Remove SFML_STATIC - using dynamic SFML now
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)

# Source files
file(GLOB ROOT_SOURCES        CONFIGURE_DEPENDS "*.cpp")
file(GLOB BASE_SOURCES        CONFIGURE_DEPENDS "Base/src/*.cpp")
file(GLOB MANAGER_SOURCES     CONFIGURE_DEPENDS "Managers/src/*.cpp")
file(GLOB SYSTEM_SOURCES      CONFIGURE_DEPENDS "Systems/src/*.cpp")
file(GLOB DATA_SOURCES        CONFIGURE_DEPENDS "DataClasses/src/*.cpp")
file(GLOB DIALOG_SOURCES       CONFIGURE_DEPENDS "Dialogs/src/*.cpp")
file(GLOB TOOL_SOURCES        CONFIGURE_DEPENDS "Tools/src/*.cpp")
file(GLOB HOT_RELOAD_SOURCES  CONFIGURE_DEPENDS "HotReloading/src/*.cpp")
file(GLOB COLLISION_SOURCES   CONFIGURE_DEPENDS "Collision/*.cpp")
file(GLOB UI_SOURCES          CONFIGURE_DEPENDS "UI/*.cpp")
file(GLOB COMPONENTS_SOURCES  CONFIGURE_DEPENDS "Components/src/*.cpp")
file(GLOB PROJECT_EXPLORER_SOURCES  CONFIGURE_DEPENDS "ProjectExplorer/src/*.cpp")
file(GLOB SERIALIZATION_SOURCES  CONFIGURE_DEPENDS "Serialization/src/*.cpp")
file(GLOB COMMAND_SOURCES     CONFIGURE_DEPENDS "Commands/*.cpp")
file(GLOB EDITOR_SOURCES      CONFIGURE_DEPENDS "Editor/src/*.cpp")
list(REMOVE_ITEM ROOT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp")

set(IMGUI_SOURCES
    imgui/imgui.cpp
    imgui/imgui_draw.cpp
    imgui/imgui_widgets.cpp
    imgui/imgui_tables.cpp
    imgui/imgui-SFML.cpp
)

add_library(ECSEngineCore SHARED
    ${ROOT_SOURCES}
    ${BASE_SOURCES}
    ${MANAGER_SOURCES}
    ${SYSTEM_SOURCES}
    ${DATA_SOURCES}
    ${TOOL_SOURCES}
    ${HOT_RELOAD_SOURCES}
    ${COLLISION_SOURCES}
    ${COMPONENTS_SOURCES}
    ${PROJECT_EXPLORER_SOURCES}
    ${UI_SOURCES}
    ${IMGUI_SOURCES}
    ${DIALOG_SOURCES}
    ${SERIALIZATION_SOURCES}
    ${COMMAND_SOURCES}
    ${EDITOR_SOURCES}
)

set_target_properties(ECSEngineCore PROPERTIES 
    WINDOWS_EXPORT_ALL_SYMBOLS ON
)

add_executable(ECSEngine main.cpp)

# Includes
target_include_directories(ECSEngineCore PUBLIC
    .
    Base/include/
    Managers/include/
    Systems/include/
    DataClasses/include/
    Tools/include/
    Dialogs/include/
    Dialogs/include/base/
    HotReloading/include/
    ProjectExplorer/include/
    Serialization/include/
    Components/
    imgui/
    include/
    Collision/
    Commands/
    UI/
    Editor/include/
)

target_include_directories(ECSEngine PRIVATE .)

if(ECSEngine_COMPILE_ALL_FOR_COVERAGE)
    add_library(ECSEngineCoverageObjects OBJECT
        ${ROOT_SOURCES}
        ${BASE_SOURCES}
        ${MANAGER_SOURCES}
        ${SYSTEM_SOURCES}
        ${DATA_SOURCES}
        ${TOOL_SOURCES}
        ${HOT_RELOAD_SOURCES}
        ${COLLISION_SOURCES}
        ${COMPONENTS_SOURCES}
        ${PROJECT_EXPLORER_SOURCES}
        ${UI_SOURCES}
        ${IMGUI_SOURCES}
        ${DIALOG_SOURCES}
        ${SERIALIZATION_SOURCES}
        ${COMMAND_SOURCES}
        ${EDITOR_SOURCES}
    )

    target_include_directories(ECSEngineCoverageObjects PRIVATE
        .
        Base/include/
        Managers/include/
        Systems/include/
        DataClasses/include/
        Tools/include/
        Dialogs/include/
        Dialogs/include/base/
        HotReloading/include/
        ProjectExplorer/include/
        Serialization/include/
        Components/
        imgui/
        include/
        Collision/
        Commands/
        UI/
        Editor/include/
    )
endif()

if(ECSEngine_ENABLE_RUNTIME)
    # Dynamic SFML
    set(SFML_STATIC_LIBRARIES FALSE)
    set(SFML_DIR "${CMAKE_SOURCE_DIR}/lib/cmake/SFML")
    find_package(SFML 2.6 COMPONENTS graphics window system audio REQUIRED)

    target_link_directories(ECSEngineCore PUBLIC "${CMAKE_SOURCE_DIR}/lib")

    # Link dynamic SFML libs (no -s suffix = dynamic, -d = debug)
    target_link_libraries(ECSEngineCore PUBLIC
        sfml-graphics-d
        sfml-window-d
        sfml-system-d
        sfml-audio-d
        opengl32
        winmm
        gdi32
    )
endif()

target_link_libraries(ECSEngine PRIVATE ECSEngineCore)

include(CTest)

if(BUILD_TESTING)
    add_executable(ECSEngineUnitTests
        Tests/TestSuite.cpp
        Base/src/ComponentTypeRegistry.cpp
        DataClasses/src/AssetReference.cpp
        DataClasses/src/Prefab.cpp
        Systems/src/EventSystem.cpp
        Systems/src/SystemManager.cpp
        Tools/src/Logger.cpp
        Commands/CommandSingletons.cpp
    )

    target_include_directories(ECSEngineUnitTests PRIVATE
        Base/include/
        DataClasses/include/
        Commands/
        Serialization/include/
        Systems/include/
        Tools/include/
        Collision/
        include/
    )

    function(add_engine_unit_test test_name)
        add_test(NAME ${test_name} COMMAND ECSEngineUnitTests ${test_name})
    endfunction()

    add_engine_unit_test(Registry.RegistersAndFindsAName)
    add_engine_unit_test(Registry.UnknownNamesAreInvalid)
    add_engine_unit_test(Registry.AssociatesAndUnregistersTypes)
    add_engine_unit_test(Vector.ArithmeticAndComparison)
    add_engine_unit_test(Vector.MathProducesExpectedResults)
    add_engine_unit_test(Vector.Vector3AndVector4SupportCoreOperations)
    add_engine_unit_test(Guid.GenerationUsesRfc4122VersionFourFormat)
    add_engine_unit_test(CommandHistory.ExecutesUndoesAndRedoes)
    add_engine_unit_test(Registry.StopsAtItsCapacity)
    add_engine_unit_test(Events.DispatchesAndUnsubscribesSafely)
    add_engine_unit_test(Events.KeepsEventChannelsIndependent)
    add_engine_unit_test(Serialization.PreservesEntityAndComponentData)
    add_engine_unit_test(Logger.DeliversLevelAndMessageToCallback)
    add_engine_unit_test(Clipboard.CopiesAndClearsSerializedEntities)
    add_engine_unit_test(Systems.UpdatesRegisteredSystems)
    add_engine_unit_test(Assets.MaintainsReferenceLifecycleAndPaths)
    add_engine_unit_test(Registry.TypeNameUsesRegisteredNameOrStripsPrefix)
    add_engine_unit_test(Registry.ProjectTypesAreDroppedButIdsAreKept)
    add_engine_unit_test(Prefab.InstancesGetUniqueGuidsAndInternalRefs)
    add_engine_unit_test(Timestep.RunsStepsIndependentOfFrameRate)
    add_engine_unit_test(Timestep.CapsStepsAndDropsBacklog)
    add_engine_unit_test(Broadphase.FindsOverlapsOnceAndSkipsFarBoxes)
    add_engine_unit_test(Broadphase.MatchesBruteForceIncludingLargeAndInvalidBoxes)
    add_engine_unit_test(Fields.TypedRoundTripAndLegacyStrings)
    add_engine_unit_test(Fields.RejectMismatchAndKeepValue)
    add_engine_unit_test(SceneFormat.MigratesOldAndRejectsNewer)
    add_engine_unit_test(Export.RefusesEngineAndProjectFolders)
    add_engine_unit_test(Export.OnlyClearsExportFolders)
endif()

if(ECSEngine_ENABLE_RUNTIME)
    # Headless check of a real project: loads and round-trips every scene and
    # prefab. Run from the engine root:
    #   build/Debug/ECSEngineProjectCheck.exe "Projects/Color Bullets"
    add_executable(ECSEngineProjectCheck Tools/ProjectCheck/ProjectCheckMain.cpp)
    target_link_libraries(ECSEngineProjectCheck PRIVATE ECSEngineCore)

    # Copy SFML DLLs next to the executables so they're found at runtime
    set(SFML_BIN_DIR "${CMAKE_SOURCE_DIR}/bin")
    foreach(exe_target ECSEngine ECSEngineProjectCheck)
        add_custom_command(TARGET ${exe_target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${SFML_BIN_DIR}/sfml-graphics-d-2.dll"
                "${SFML_BIN_DIR}/sfml-window-d-2.dll"
                "${SFML_BIN_DIR}/sfml-system-d-2.dll"
                "${SFML_BIN_DIR}/sfml-audio-d-2.dll"
                "${SFML_BIN_DIR}/OpenAL32.dll"
                $<TARGET_FILE_DIR:${exe_target}>
        )
    endforeach()
endif()