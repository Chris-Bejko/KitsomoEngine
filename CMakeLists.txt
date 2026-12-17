cmake_minimum_required(VERSION 3.20)
project(ECSEngine)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ECSEngine_ENABLE_RUNTIME "Enable SFML-dependent engine runtime targets" ON)
option(ECSEngine_COMPILE_ALL_FOR_COVERAGE "Compile all engine source files into a coverage-only object target" OFF)

# Remove SFML_STATIC - using dynamic SFML now
if(WIN32)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    # Every library and executable also looks for the libraries it needs in
    # its own folder, like Windows does for DLLs. An exported game ships them
    # all next to the executable.
    set(CMAKE_BUILD_RPATH "$ORIGIN")
endif()

# ============================================================================
# Sources
#
#   Core    ECSEngineCore.dll: entities, components, systems, physics,
#           serialization, assets, scenes, loading the scripts DLL.
#           No ImGui. Linked by the editor, the exported game and the
#           project's scripts DLL.
#   Editor  object library linked into the editor executable: ImGui,
#           dialogs, inspector drawers, gizmos, undo/clipboard, the project
#           explorer, the exporter, EditorApp and the scene tools.
#           (An OBJECT library, not STATIC: dialogs self-register through
#           static initialisers, which a static library would drop.)
# ============================================================================
file(GLOB BASE_SOURCES             CONFIGURE_DEPENDS "Base/src/*.cpp")
file(GLOB MANAGER_SOURCES          CONFIGURE_DEPENDS "Managers/src/*.cpp")
file(GLOB SYSTEM_SOURCES           CONFIGURE_DEPENDS "Systems/src/*.cpp")
file(GLOB DATA_SOURCES             CONFIGURE_DEPENDS "DataClasses/src/*.cpp")
file(GLOB TOOL_SOURCES             CONFIGURE_DEPENDS "Tools/src/*.cpp")
file(GLOB HOT_RELOAD_SOURCES       CONFIGURE_DEPENDS "HotReloading/src/*.cpp")
file(GLOB COLLISION_SOURCES        CONFIGURE_DEPENDS "Collision/*.cpp")
file(GLOB UI_SOURCES               CONFIGURE_DEPENDS "UI/*.cpp")
file(GLOB COMPONENTS_SOURCES       CONFIGURE_DEPENDS "Components/src/*.cpp")
file(GLOB SERIALIZATION_SOURCES    CONFIGURE_DEPENDS "Serialization/src/*.cpp")
file(GLOB RUNTIME_SOURCES          CONFIGURE_DEPENDS "Runtime/src/*.cpp")

file(GLOB DIALOG_SOURCES           CONFIGURE_DEPENDS "Dialogs/src/*.cpp")
file(GLOB EDITOR_TOOL_SOURCES      CONFIGURE_DEPENDS "Editor/src/*.cpp")
file(GLOB PROJECT_EXPLORER_SOURCES CONFIGURE_DEPENDS "ProjectExplorer/src/*.cpp")
file(GLOB COMMAND_SOURCES          CONFIGURE_DEPENDS "Commands/*.cpp")

set(IMGUI_SOURCES
    imgui/imgui.cpp
    imgui/imgui_draw.cpp
    imgui/imgui_widgets.cpp
    imgui/imgui_tables.cpp
    imgui/imgui-SFML.cpp
)

set(CORE_SOURCES
    Engine.cpp
    ${BASE_SOURCES}
    ${MANAGER_SOURCES}
    ${SYSTEM_SOURCES}
    ${DATA_SOURCES}
    ${TOOL_SOURCES}
    ${HOT_RELOAD_SOURCES}
    ${COLLISION_SOURCES}
    ${UI_SOURCES}
    ${COMPONENTS_SOURCES}
    ${SERIALIZATION_SOURCES}
    ${RUNTIME_SOURCES}
)

set(EDITOR_SOURCES
    ${DIALOG_SOURCES}
    ${EDITOR_TOOL_SOURCES}
    ${PROJECT_EXPLORER_SOURCES}
    ${COMMAND_SOURCES}
    ${IMGUI_SOURCES}
)

# Header folders. Core's deliberately exclude imgui/ and the editor folders,
# so any core file that includes an editor header fails to compile.
set(CORE_INCLUDE_DIRS
    .
    Base/include/
    Managers/include/
    Systems/include/
    DataClasses/include/
    Tools/include/
    HotReloading/include/
    Serialization/include/
    Runtime/include/
    Components/
    include/
    Collision/
    UI/
)
set(EDITOR_INCLUDE_DIRS
    Dialogs/include/
    Dialogs/include/base/
    Editor/include/
    ProjectExplorer/include/
    Commands/
    imgui/
)

add_library(ECSEngineCore SHARED ${CORE_SOURCES})
set_target_properties(ECSEngineCore PROPERTIES
    WINDOWS_EXPORT_ALL_SYMBOLS ON
)
target_include_directories(ECSEngineCore PUBLIC ${CORE_INCLUDE_DIRS})

add_library(ECSEngineEditor OBJECT ${EDITOR_SOURCES})
target_include_directories(ECSEngineEditor PUBLIC ${EDITOR_INCLUDE_DIRS})
target_link_libraries(ECSEngineEditor PUBLIC ECSEngineCore)

add_executable(ECSEngine main.cpp)
target_link_libraries(ECSEngine PRIVATE ECSEngineEditor ECSEngineCore)

if(ECSEngine_COMPILE_ALL_FOR_COVERAGE)
    add_library(ECSEngineCoverageObjects OBJECT
        ${CORE_SOURCES}
        ${EDITOR_SOURCES}
    )

    target_include_directories(ECSEngineCoverageObjects PRIVATE
        ${CORE_INCLUDE_DIRS}
        ${EDITOR_INCLUDE_DIRS}
    )
endif()

if(ECSEngine_ENABLE_RUNTIME)
    if(WIN32)
        # Dynamic SFML, prebuilt MSVC binaries bundled in lib/ and bin/
        set(SFML_STATIC_LIBRARIES FALSE)
        set(SFML_DIR "${CMAKE_SOURCE_DIR}/lib/cmake/SFML")
        find_package(SFML 2.6 COMPONENTS graphics window system audio REQUIRED)

        target_link_directories(ECSEngineCore PUBLIC "${CMAKE_SOURCE_DIR}/lib")

        # Link dynamic SFML libs (no -s suffix = dynamic; -d = debug, used by the
        # Debug configuration only, so Release builds link release SFML).
        set(SFML_SUFFIX "$<$<CONFIG:Debug>:-d>")
        target_link_libraries(ECSEngineCore PUBLIC
            sfml-graphics${SFML_SUFFIX}
            sfml-window${SFML_SUFFIX}
            sfml-system${SFML_SUFFIX}
            sfml-audio${SFML_SUFFIX}
            opengl32
            winmm
            gdi32
        )
    else()
        # Linux/macOS: build SFML 2.6 from source. Distros now package SFML 3,
        # whose API is incompatible, and building it ourselves puts it where
        # the project scripts and the exporter expect it (build/<Config>/,
        # next to the engine, like the DLLs on Windows). Build dependencies
        # on Debian/Ubuntu:
        #   libx11-dev libxrandr-dev libxcursor-dev libxi-dev libudev-dev
        #   libgl1-mesa-dev libfreetype-dev libopenal-dev libflac-dev
        #   libvorbis-dev
        include(FetchContent)
        set(BUILD_SHARED_LIBS ON CACHE BOOL "Build SFML as shared libraries" FORCE)
        set(SFML_BUILD_NETWORK  OFF CACHE BOOL "" FORCE)
        set(SFML_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(SFML_BUILD_DOC      OFF CACHE BOOL "" FORCE)
        set(SFML_BUILD_TEST_SUITE OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(SFML
            GIT_REPOSITORY https://github.com/SFML/SFML.git
            GIT_TAG 2.6.2
            GIT_SHALLOW ON
            SYSTEM
        )
        FetchContent_MakeAvailable(SFML)
        set_target_properties(sfml-system sfml-window sfml-graphics sfml-audio PROPERTIES
            LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>"
        )

        find_package(OpenGL REQUIRED)
        # SFML's targets carry their own debug postfix, so no -d suffix here.
        target_link_libraries(ECSEngineCore PUBLIC
            sfml-graphics
            sfml-window
            sfml-system
            sfml-audio
            OpenGL::GL
            ${CMAKE_DL_LIBS}
        )
    endif()
endif()

include(CTest)

if(BUILD_TESTING)
    # Unit tests: compile the few engine sources they test directly, so they
    # need neither SFML nor the engine library (CI builds them with
    # ECSEngine_ENABLE_RUNTIME=OFF).
    add_executable(ECSEngineUnitTests
        Tests/TestSuite.cpp
        Base/src/ComponentTypeRegistry.cpp
        Base/src/Component.cpp
        Base/src/ObjectRegistry.cpp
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
        Editor/include/
        Collision/
        include/
    )

    function(add_engine_unit_test test_name)
        add_test(NAME ${test_name} COMMAND ECSEngineUnitTests ${test_name})
        set_tests_properties(${test_name} PROPERTIES LABELS unit)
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
    add_engine_unit_test(Handle.ReadsNullOnceTheObjectIsDestroyed)
    add_engine_unit_test(Assets.PathsAreStoredRelativeToTheProject)
endif()

if(BUILD_TESTING AND ECSEngine_ENABLE_RUNTIME)
    # Integration tests: the real engine working together, each test in its own
    # process. Entity-level tests use the engine library directly; engine-level
    # tests start the engine headless (a hidden window: needs a display, CI
    # uses xvfb) with a throwaway project. Run them with
    #   ctest --preset linux -L integration     (Windows: ctest --test-dir build -C Debug -L integration)
    # A new INTEGRATION_TEST(Name) must also be listed below.
    add_executable(ECSEngineIntegrationTests
        Tests/IntegrationMain.cpp
        Tests/IntegrationSuite.cpp
        Tests/EngineIntegrationTests.cpp
        Tests/HotReloadIntegrationTests.cpp
    )
    target_include_directories(ECSEngineIntegrationTests PRIVATE Tests/)
    # EditorApp (play mode) lives in the editor library.
    target_link_libraries(ECSEngineIntegrationTests PRIVATE ECSEngineEditor ECSEngineCore)

    function(add_engine_integration_test test_name)
        add_test(NAME Integration.${test_name} COMMAND ECSEngineIntegrationTests ${test_name})
        # From the engine root: the engine loads its font from Assets/ there.
        set_tests_properties(Integration.${test_name} PROPERTIES
            LABELS "integration;${ARGN}"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        )
    endfunction()

    # Entities and components, no engine (Tests/IntegrationSuite.cpp)
    add_engine_integration_test(EntityManagerLifecycle)
    add_engine_integration_test(EntityHierarchyAndTransforms)
    add_engine_integration_test(EntityActiveHierarchy)
    add_engine_integration_test(EntityManagerRemovesPendingEntities)
    add_engine_integration_test(EntitySerializesComponentFields)
    add_engine_integration_test(EntityComponentLifecycle)
    add_engine_integration_test(EntityManagerClearsInspectorState)
    add_engine_integration_test(EntityManagerSerializesEntitySet)

    # The engine, headless (Tests/EngineIntegrationTests.cpp)
    add_engine_integration_test(SceneSaveLoadRoundTrip engine)
    add_engine_integration_test(SceneReplaceKeepsPersistentEntities engine)
    add_engine_integration_test(SceneEmptySceneLoadsAndMissingSceneFails engine)
    add_engine_integration_test(SceneReferencesResolveAfterLoad engine)
    add_engine_integration_test(PrefabInstancesAreIndependentCopies engine)
    add_engine_integration_test(PrefabInternalReferencesPointIntoTheInstance engine)
    add_engine_integration_test(PlayModeStopRestoresTheEditScene engine)
    add_engine_integration_test(PhysicsGravityAcceleratesBodies engine)
    add_engine_integration_test(PhysicsIsIndependentOfFrameRate engine)
    add_engine_integration_test(PhysicsForcesImpulsesAndVelocityChanges engine)
    add_engine_integration_test(PhysicsBodyLandsOnStaticFloor engine)
    add_engine_integration_test(CollisionCallbacksEnterStayExit engine)
    add_engine_integration_test(CollisionTriggersDontPushBodies engine)
    add_engine_integration_test(CollisionInactiveEntitiesAreIgnored engine)
    add_engine_integration_test(CollisionDestroyingAnEntityInACallbackIsSafe engine)
    add_engine_integration_test(DestroyRemovesChildrenAndNullsHandles engine)

    # Hot reload with the real script compiler: needs Python 3 and CMake, and
    # takes a while (Tests/HotReloadIntegrationTests.cpp)
    add_engine_integration_test(HotReloadKeepsTheSceneAndRunsTheNewCode engine slow)
endif()

if(ECSEngine_ENABLE_RUNTIME)
    # Headless check of a real project: loads and round-trips every scene and
    # prefab. Run from the engine root:
    #   build/Debug/ECSEngineProjectCheck.exe "Projects/Color Bullets"
    add_executable(ECSEngineProjectCheck Tools/ProjectCheck/ProjectCheckMain.cpp)
    # Uses EditorApp (Play/Stop) and the exporter, so it links the editor too.
    target_link_libraries(ECSEngineProjectCheck PRIVATE ECSEngineEditor ECSEngineCore)

    # Copy SFML DLLs next to the executables so they're found at runtime.
    # (On Linux the executables find SFML's shared libraries through RPATH.)
    set(SFML_BIN_DIR "${CMAKE_SOURCE_DIR}/bin")
    if(WIN32)
        set(SFML_DLL_TARGETS ECSEngine ECSEngineProjectCheck)
        if(TARGET ECSEngineIntegrationTests)
            list(APPEND SFML_DLL_TARGETS ECSEngineIntegrationTests)
        endif()
        foreach(exe_target ${SFML_DLL_TARGETS})
            add_custom_command(TARGET ${exe_target} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${SFML_BIN_DIR}/sfml-graphics${SFML_SUFFIX}-2.dll"
                    "${SFML_BIN_DIR}/sfml-window${SFML_SUFFIX}-2.dll"
                    "${SFML_BIN_DIR}/sfml-system${SFML_SUFFIX}-2.dll"
                    "${SFML_BIN_DIR}/sfml-audio${SFML_SUFFIX}-2.dll"
                    "${SFML_BIN_DIR}/OpenAL32.dll"
                    $<TARGET_FILE_DIR:${exe_target}>
            )
        endforeach()
    endif()
endif()