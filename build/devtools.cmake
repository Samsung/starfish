# Keep npm's mutable state and the runtime files separate in each build.
SET (DEVTOOLS_SOURCE "${BROWSER_UI_SOURCE}/devtools")
SET (DEVTOOLS_WORK "${OUTPUT_DIRECTORY}/devtools")
SET (DEVTOOLS_UI "${OUTPUT_DIRECTORY}/browser-ui")
SET (STARFISH_DEVTOOLS_BUNDLE "" CACHE FILEPATH
    "Prebuilt devtools.js for offline or cross builds (empty builds with npm)")

IF (STARFISH_DEVTOOLS_BUNDLE)
    IF (NOT EXISTS "${STARFISH_DEVTOOLS_BUNDLE}" OR IS_DIRECTORY "${STARFISH_DEVTOOLS_BUNDLE}")
        MESSAGE (FATAL_ERROR "Missing DevTools bundle: ${STARFISH_DEVTOOLS_BUNDLE}")
    ENDIF()
    SET (DEVTOOLS_JS "${STARFISH_DEVTOOLS_BUNDLE}")
ELSE()
    FIND_PROGRAM (DEVTOOLS_NODE node NO_CMAKE_FIND_ROOT_PATH)
    FIND_PROGRAM (DEVTOOLS_NPM npm NO_CMAKE_FIND_ROOT_PATH)
    IF (NOT DEVTOOLS_NODE OR NOT DEVTOOLS_NPM)
        MESSAGE (FATAL_ERROR "STARFISH_DEVTOOLS needs host Node.js and npm or STARFISH_DEVTOOLS_BUNDLE")
    ENDIF()
    EXECUTE_PROCESS (COMMAND "${DEVTOOLS_NODE}" -e "process.exit(Number(process.versions.node.split('.')[0]) >= 18 ? 0 : 1)"
        RESULT_VARIABLE DEVTOOLS_NODE_STATUS)
    IF (NOT DEVTOOLS_NODE_STATUS EQUAL 0)
        MESSAGE (FATAL_ERROR "The DevTools build needs Node.js 18 or newer")
    ENDIF()

    FOREACH (INPUT package.json package-lock.json tsconfig.json devtools.ts
                   components/TabbedPane.ts components/toolbar.ts)
        CONFIGURE_FILE ("${DEVTOOLS_SOURCE}/${INPUT}" "${DEVTOOLS_WORK}/${INPUT}" COPYONLY)
        LIST (APPEND DEVTOOLS_INPUTS "${DEVTOOLS_WORK}/${INPUT}")
    ENDFOREACH()
    SET (DEVTOOLS_DEPS "${DEVTOOLS_WORK}/node_modules/.installed")
    ADD_CUSTOM_COMMAND (OUTPUT "${DEVTOOLS_DEPS}"
        COMMAND "${DEVTOOLS_NPM}" ci --ignore-scripts --include=dev --include=optional --no-audit --no-fund
        COMMAND "${CMAKE_COMMAND}" -E touch "${DEVTOOLS_DEPS}"
        DEPENDS "${DEVTOOLS_WORK}/package.json" "${DEVTOOLS_WORK}/package-lock.json"
        WORKING_DIRECTORY "${DEVTOOLS_WORK}" VERBATIM)
    SET (DEVTOOLS_JS "${DEVTOOLS_WORK}/dist/devtools.js")
    ADD_CUSTOM_COMMAND (OUTPUT "${DEVTOOLS_JS}"
        COMMAND "${DEVTOOLS_NPM}" run build
        DEPENDS "${DEVTOOLS_DEPS}" ${DEVTOOLS_INPUTS}
        WORKING_DIRECTORY "${DEVTOOLS_WORK}" VERBATIM)
ENDIF()

# Only the staged console page opts into Lit. The source page remains
# directly usable by plain Browser Mode even after an enabled build.
LIST (APPEND BROWSER_UI_FILES "${DEVTOOLS_SOURCE}/theme.css" "${DEVTOOLS_SOURCE}/lit-LICENSE.txt")
FOREACH (ASSET IN LISTS BROWSER_UI_FILES)
    GET_FILENAME_COMPONENT (NAME "${ASSET}" NAME)
    CONFIGURE_FILE ("${ASSET}" "${DEVTOOLS_UI}/${NAME}" COPYONLY)
ENDFOREACH()
SET_PROPERTY (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${BROWSER_UI_SOURCE}/console.html")
FILE (READ "${BROWSER_UI_SOURCE}/console.html" CONSOLE_HTML)
STRING (REPLACE "</head>" "<link rel=\"stylesheet\" href=\"theme.css\">\n</head>"
    CONSOLE_HTML "${CONSOLE_HTML}")
STRING (REPLACE "<!-- DEVTOOLS -->" "<script src=\"devtools.js\"></script>"
    CONSOLE_HTML "${CONSOLE_HTML}")
FILE (GENERATE OUTPUT "${DEVTOOLS_UI}/console.html" CONTENT "${CONSOLE_HTML}")
ADD_CUSTOM_TARGET (browser-devtools
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${DEVTOOLS_JS}" "${DEVTOOLS_UI}/devtools.js"
    DEPENDS "${DEVTOOLS_JS}" VERBATIM)
LIST (APPEND BROWSER_UI_FILES "${DEVTOOLS_UI}/console.html" "${DEVTOOLS_UI}/devtools.js")
