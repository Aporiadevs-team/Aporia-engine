# ---------------------------------------------------------------------------
# Aporia source patches ("mixins") — build-time overlay of the engine sources.
#
# Идея: хост-проект не форкает движок и не грязнит его рабочее дерево. Он
# подкладывает папку с *.patch, а сборщик строит DLL из ТЕНЕВОГО слепка
# исходников, к которому эти патчи уже применены. Механика та же, что у
# ExternalProject/FetchContent (шаг patch + теневой source dir), но без
# stamp-файлов: тень каждый configure пересоздаётся из чистого источника,
# поэтому повторное применение патча физически невозможно.
#
# Ключевое следствие: публичные заголовки патчить МОЖНО. И хост, и DLL видят
# один и тот же пропатченный заголовок (он приходит через INTERFACE include
# директории), так что ABI разъехаться не может.
#
# ---------------------------------------------------------------------------
# Опции (см. cmake/Options.cmake):
#   APORIA_ENABLE_PATCHES  ON  — выключить слой полностью
#   APORIA_PATCHES_DIR     ""  — папка с *.patch. Пусто => автопоиск
#                                <host>/Aporia-patches. Задана явно, но её нет
#                                => FATAL_ERROR (опечатка не должна молча
#                                отключать патчи).
#
# Что задаёт этот файл (дальше читают Sources/Shaders/CMakeLists):
#   APORIA_SRC_DIR            каталог src/ (тень или оригинал)
#   APORIA_INCLUDE_DIR        каталог include/
#   APORIA_API_INCLUDE_DIR    каталог extern/Aporia-API/include
#   APORIA_SHADER_DIR         каталог shaders/
#   APORIA_PATCH_LINK_SCRIPT  опциональный link.cmake из папки патчей
#   APORIA_PATCHES_APPLIED    список применённых целей
#
# ---------------------------------------------------------------------------
# ФОРМАТ .patch
#
#   Файл = заголовок из @-директив + блоки, размеченные @@-маркерами.
#   Раскладка патчей по подпапкам — произвольная (это только для людей);
#   цель задаётся директивой @patch. Применение — в алфавитном порядке имён
#   файлов, поэтому для явного порядка уместны префиксы 01-, 02-, ...
#
#   Директивы заголовка (в колонке 0):
#     @patch <rel/path>   цель относительно корня движка. Обязательна.
#     @kind  patch|add|replace|delete   по умолчанию patch
#     @sha256 <hex>       подпись цели ДО патча; не совпала => FATAL_ERROR
#     @desc  <текст>      человекочитаемое пояснение, печатается в отчёте
#
#   kind=patch, блоки:
#     @@ replace
#     <якорь: дословный фрагмент файла, ровно ОДИН на файл>
#     @@ with
#     <чем заменить>
#     @@ end
#
#     @@ append
#     <добавить в конец файла>
#     @@ end
#
#     @@ prepend
#     <добавить в начало файла>
#     @@ end
#
#   kind=add | kind=replace (полная замена файла), блок:
#     @@ body
#     <весь новый контент файла>
#     @@ end
#
#   kind=delete: только заголовок, блоков нет.
#
#   Якорь ищется ПО СОДЕРЖИМОМУ, а не по номерам строк: 0 совпадений и >1
#   совпадения — это FATAL_ERROR, а не тихий skip. Номера строк в движке
#   плавают, контент якоря — нет.
#
#   Окончания строк: и файл-цель, и сам .patch нормализуются CRLF -> LF перед
#   сопоставлением, поэтому патч одинаково работает независимо от того, как его
#   сохранил редактор.
#
#   Разрешённые префиксы цели: src/  include/  extern/Aporia-API/include/
#   shaders/  (т.е. только то, что реально участвует в сборке).
#
#   Опционально в корне папки патчей кладётся link.cmake — он include-ится сразу
#   после add_library(AporiaEngine) и может добавлять target_link_libraries /
#   target_include_directories / defines. Нужен, когда mixin тянет внешнюю либу
#   (например SVG-рендер).
# ---------------------------------------------------------------------------

if(NOT DEFINED APORIA_ENABLE_PATCHES)
    set(APORIA_ENABLE_PATCHES ON)
endif()

# Корень движка: этот файл лежит в <root>/cmake, значит ".." и есть root.
# get_filename_component(ABSOLUTE) заодно сворачивает "/.." — в отличие от
# cmake_path, который называет нормализацию по-разному в разных версиях CMake.
get_filename_component(_aporia_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

# --- defaults: без патчей все пути указывают на оригинальное дерево ----------
set(APORIA_SRC_DIR         "${_aporia_root}/src")
set(APORIA_INCLUDE_DIR     "${_aporia_root}/include")
set(APORIA_API_INCLUDE_DIR "${_aporia_root}/extern/Aporia-API/include")
set(APORIA_SHADER_DIR      "${_aporia_root}/shaders")
set(APORIA_PATCH_LINK_SCRIPT "")
set(APORIA_PATCHES_APPLIED "")

if(NOT APORIA_ENABLE_PATCHES)
    return()
endif()

# --- где лежат патчи --------------------------------------------------------
set(_aporia_pdir "${APORIA_PATCHES_DIR}")
set(_aporia_explicit ON)
if(_aporia_pdir STREQUAL "")
    set(_aporia_pdir "${CMAKE_SOURCE_DIR}/Aporia-patches")
    set(_aporia_explicit OFF)
endif()

if(NOT IS_DIRECTORY "${_aporia_pdir}")
    if(_aporia_explicit)
        message(FATAL_ERROR
            "[aporia-patches] APORIA_PATCHES_DIR='${_aporia_pdir}' does not exist. "
            "It was set explicitly, so this is an error, not a silent disable.")
    endif()
    return()
endif()

file(GLOB_RECURSE _aporia_patches CONFIGURE_DEPENDS "${_aporia_pdir}/*.patch")
list(SORT _aporia_patches)

# Любая правка внутри .patch (а не только добавление/удаление файла) должна
# заново гонять configure — иначе изменённый патч молча не попадёт в сборку.
if(_aporia_patches)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${_aporia_patches})
endif()

if(NOT _aporia_patches)
    message(STATUS "[aporia-patches] '${_aporia_pdir}' has no *.patch — building unpatched")
    return()
endif()

# --- теневой слепок исходников ---------------------------------------------
set(APORIA_STAGE "${CMAKE_BINARY_DIR}/_aporia/stage")
file(REMOVE_RECURSE "${APORIA_STAGE}")
file(MAKE_DIRECTORY "${APORIA_STAGE}/extern/Aporia-API")
file(COPY "${_aporia_root}/src"     DESTINATION "${APORIA_STAGE}")
file(COPY "${_aporia_root}/include" DESTINATION "${APORIA_STAGE}")
if(EXISTS "${_aporia_root}/shaders")
    file(COPY "${_aporia_root}/shaders" DESTINATION "${APORIA_STAGE}")
endif()
if(EXISTS "${_aporia_root}/extern/Aporia-API/include")
    file(COPY "${_aporia_root}/extern/Aporia-API/include"
         DESTINATION "${APORIA_STAGE}/extern/Aporia-API")
endif()

# --- helpers (чистый CMake, без внешних утилит) -----------------------------

# Читает файл и нормализует CRLF -> LF.
function(_aporia_load path out_var)
    file(READ "${path}" _text)
    string(REPLACE "\r\n" "\n" _text "${_text}")
    set(${out_var} "${_text}" PARENT_SCOPE)
endfunction()

# Отрезает ровно один перевод строки в конце: замыкающий \n блока — артефакт
# разметки (@@-маркер «съедает» свою строку), а не контент.
function(_aporia_rstrip_one_nl text out_var)
    string(LENGTH "${text}" _len)
    if(_len GREATER 0)
        math(EXPR _last "${_len} - 1")
        string(SUBSTRING "${text}" ${_last} 1 _tail)
        if(_tail STREQUAL "\n")
            string(SUBSTRING "${text}" 0 ${_last} text)
        endif()
    endif()
    set(${out_var} "${text}" PARENT_SCOPE)
endfunction()

# Значение @key из заголовка (пустая строка, если директивы нет).
function(_aporia_directive head key out_var)
    string(REGEX MATCH "\n@${key}[ \t]+([^\n]+)" _match "${head}")
    set(_value "${CMAKE_MATCH_1}")
    string(REGEX REPLACE "[ \t]+$" "" _value "${_value}")
    set(${out_var} "${_value}" PARENT_SCOPE)
endfunction()

# Ищет needle, начиная с offset. string(FIND) НЕ умеет начинать поиск с
# позиции (у него есть только REVERSE), поэтому режем хвост и сдвигаем индекс.
function(_aporia_find haystack needle from out_var)
    string(LENGTH "${haystack}" _hlen)
    if(NOT from MATCHES "^[0-9]+$" OR from GREATER _hlen)
        set(${out_var} -1 PARENT_SCOPE)
        return()
    endif()
    string(SUBSTRING "${haystack}" ${from} -1 _tail)
    string(FIND "${_tail}" "${needle}" _rel)
    if(_rel LESS 0)
        set(${out_var} -1 PARENT_SCOPE)
    else()
        math(EXPR _abs "${from} + ${_rel}")
        set(${out_var} ${_abs} PARENT_SCOPE)
    endif()
endfunction()

# --- применяем один .patch --------------------------------------------------
function(_aporia_apply patch)
    _aporia_load("${patch}" T)

    # Заголовок = всё до первого @@-маркера.
    string(LENGTH "${T}" tlen)
    string(FIND "${T}" "\n@@ " m0)
    if(m0 LESS 0)
        set(head "\n${T}")
        set(body "")
    else()
        string(SUBSTRING "${T}" 0 ${m0} head)
        set(head "\n${head}")
        math(EXPR rest "${tlen} - ${m0}")
        string(SUBSTRING "${T}" ${m0} ${rest} body)
    endif()

    _aporia_directive("${head}" "patch"  rel)
    _aporia_directive("${head}" "kind"   kind)
    _aporia_directive("${head}" "sha256" want_sha)
    _aporia_directive("${head}" "desc"   desc)
    if(kind STREQUAL "")
        set(kind patch)
    endif()

    if(rel STREQUAL "")
        message(FATAL_ERROR "[aporia-patches] ${patch}: missing '@patch <path>'")
    endif()
    if(rel MATCHES "\\.\\." OR rel MATCHES "^/" OR rel MATCHES "^[A-Za-z]:")
        message(FATAL_ERROR
            "[aporia-patches] ${patch}: '@patch ${rel}' must be a relative path "
            "inside the engine tree (no '..', no absolute paths).")
    endif()
    if(NOT rel MATCHES "^(src|include|shaders|extern/Aporia-API/include)/")
        message(FATAL_ERROR
            "[aporia-patches] ${patch}: '@patch ${rel}' targets a path that does "
            "not take part in the build. Allowed prefixes: src/, include/, "
            "shaders/, extern/Aporia-API/include/.")
    endif()

    set(target "${APORIA_STAGE}/${rel}")
    set(have_target OFF)
    if(EXISTS "${target}")
        set(have_target ON)
    endif()

    # --- kind=delete --------------------------------------------------------
    if(kind STREQUAL "delete")
        if(NOT have_target)
            message(FATAL_ERROR "[aporia-patches] ${patch}: target '${rel}' not found")
        endif()
        file(REMOVE "${target}")
        message(STATUS "[aporia-patches] delete   ${rel}  ${desc}")
        set(APORIA_PATCHES_APPLIED "${APORIA_PATCHES_APPLIED};${rel}:delete"
            PARENT_SCOPE)
        return()
    endif()

    if(have_target)
        _aporia_load("${target}" content)
    else()
        set(content "")
    endif()

    if(NOT kind STREQUAL "add" AND NOT have_target)
        message(FATAL_ERROR
            "[aporia-patches] ${patch}: target '${rel}' does not exist. "
            "Use '@kind add' to introduce a new file.")
    endif()
    if(kind STREQUAL "add" AND have_target)
        message(FATAL_ERROR
            "[aporia-patches] ${patch}: '@kind add' but '${rel}' already exists. "
            "Use '@kind replace' to overwrite it.")
    endif()

    set(have_sha "")
    if(NOT want_sha STREQUAL "")
        string(SHA256 have_sha "${content}")
    endif()

    # --- разворачиваем блоки -------------------------------------------------
    # Каждый блок: "\n@@ <имя>\n<контент>". Идём строго слева направо; на каждой
    # итерации cursor гарантированно растёт (проверено ниже), плюс жёсткий лимит
    # итераций, чтобы ошибка парсинга не превращалась в бесконечный цикл.
    set(cursor 0)
    set(anchor "")
    set(applied 0)
    set(guard 0)
    string(LENGTH "${body}" blen)

    while(cursor LESS blen)
        math(EXPR guard "${guard} + 1")
        if(guard GREATER 4000)
            message(FATAL_ERROR
                "[aporia-patches] ${patch}: block scanner exceeded 4000 iterations — "
                "malformed @@ markup.")
        endif()

        _aporia_find("${body}" "\n@@ " ${cursor} mp)
        if(mp LESS 0)
            break()
        endif()

        # Имя маркера = текст между "\n@@ " и концом этой строки.
        math(EXPR name_at "${mp} + 4")
        _aporia_find("${body}" "\n" ${name_at} ne)
        if(ne LESS 0)
            message(FATAL_ERROR
                "[aporia-patches] ${patch}: unterminated '@@' marker at offset ${mp}.")
        endif()
        math(EXPR name_len "${ne} - ${name_at}")
        string(SUBSTRING "${body}" ${name_at} ${name_len} name)
        math(EXPR seg_at "${ne} + 1")
        # Контент блока — до следующего @@-маркера (или до конца).
        _aporia_find("${body}" "\n@@ " ${seg_at} nmp)
        if(nmp LESS 0)
            set(nmp ${blen})
        endif()
        math(EXPR seg_len "${nmp} - ${seg_at}")
        if(seg_len LESS 0)
            set(seg_len 0)
        endif()
        string(SUBSTRING "${body}" ${seg_at} ${seg_len} seg)
        _aporia_rstrip_one_nl("${seg}" seg)

        if(name STREQUAL "body" OR name STREQUAL "full")
            set(content "${seg}")
            math(EXPR applied "${applied} + 1")
        elseif(name STREQUAL "append")
            if(NOT content STREQUAL "")
                string(APPEND content "\n")
            endif()
            string(APPEND content "${seg}")
            math(EXPR applied "${applied} + 1")
        elseif(name STREQUAL "prepend")
            set(content "${seg}\n${content}")
            math(EXPR applied "${applied} + 1")
        elseif(name STREQUAL "replace")
            set(anchor "${seg}")
        elseif(name STREQUAL "with")
            if(anchor STREQUAL "")
                message(FATAL_ERROR
                    "[aporia-patches] ${patch}: '@@ with' without a preceding "
                    "'@@ replace'")
            endif()
            # Считаем вхождения якоря подстановкой уникального токена.
            string(REPLACE "${anchor}" "@@APORIAHIT@@" probe "${content}")
            string(REGEX MATCHALL "@@APORIAHIT@@" hits "${probe}")
            list(LENGTH hits hits_n)
            if(hits_n EQUAL 0)
                string(SUBSTRING "${anchor}" 0 240 preview "${anchor}")
                message(FATAL_ERROR
                    "[aporia-patches] ${patch}: anchor not found in '${rel}'.\n"
                    "  anchor (first 240 chars):\n----\n${preview}\n----\n"
                    "  Either the code moved (update the anchor), or indentation/"
                    "tabs differ from the file.")
            endif()
            if(hits_n GREATER 1)
                message(FATAL_ERROR
                    "[aporia-patches] ${patch}: anchor is ambiguous — it occurs "
                    "${hits_n} times in '${rel}'. Widen the anchor until it is unique.")
            endif()
            string(REPLACE "${anchor}" "${seg}" content "${content}")
            set(anchor "")
            math(EXPR applied "${applied} + 1")
        elseif(name STREQUAL "end")
            # явный разделитель блока, действия нет
        else()
            message(FATAL_ERROR
                "[aporia-patches] ${patch}: unknown block marker '@@ ${name}' "
                "(expected replace/with/append/prepend/body/end)")
        endif()

        # Курсор всегда переводим ЗА текущий маркер — иначе зацикливание.
        if(ne GREATER cursor)
            set(cursor ${ne})
        else()
            math(EXPR cursor "${mp} + 4")
        endif()
    endwhile()

    if(applied EQUAL 0)
        message(FATAL_ERROR
            "[aporia-patches] ${patch}: no blocks applied (kind=${kind}, "
            "target=${rel}). A patch file must contain at least one @@ block.")
    endif()

    # --- подпись цели --------------------------------------------------------
    if(NOT want_sha STREQUAL "" AND NOT want_sha STREQUAL have_sha)
        message(FATAL_ERROR
            "[aporia-patches] ${patch}: '@patch ${rel}' does not match its "
            "recorded signature.\n"
            "  expected sha256 : ${want_sha}\n"
            "  actual sha256   : ${have_sha}\n"
            "  The file moved under the patch. Re-check the anchors, then update "
            "@sha256 to the value above.")
    endif()

    get_filename_component(target_dir "${target}" DIRECTORY)
    file(MAKE_DIRECTORY "${target_dir}")
    file(WRITE "${target}" "${content}")

    set(APORIA_PATCHES_APPLIED "${APORIA_PATCHES_APPLIED};${rel}:${kind}"
        PARENT_SCOPE)
    if(rel MATCHES "^(include|extern/Aporia-API/include)/")
        set(APORIA_PATCH_TOUCHED_HEADERS ON PARENT_SCOPE)
    endif()

    message(STATUS "[aporia-patches] ${kind}  ${rel}  (${applied} block(s)) ${desc}")
endfunction()

# --- прогоняем все патчи ----------------------------------------------------
message(STATUS "[aporia-patches] overlay '${_aporia_pdir}' -> '${APORIA_STAGE}'")

set(APORIA_PATCH_TOUCHED_HEADERS OFF)
foreach(patch IN LISTS _aporia_patches)
    _aporia_apply("${patch}")
endforeach()

# --- перенаправляем сборку на тень ------------------------------------------
set(APORIA_SRC_DIR         "${APORIA_STAGE}/src")
set(APORIA_INCLUDE_DIR     "${APORIA_STAGE}/include")
set(APORIA_API_INCLUDE_DIR "${APORIA_STAGE}/extern/Aporia-API/include")
set(APORIA_SHADER_DIR      "${APORIA_STAGE}/shaders")

if(EXISTS "${_aporia_pdir}/link.cmake")
    set(APORIA_PATCH_LINK_SCRIPT "${_aporia_pdir}/link.cmake")
endif()

list(LENGTH APORIA_PATCHES_APPLIED APORIA_PATCH_COUNT)
message(STATUS "[aporia-patches] ${APORIA_PATCH_COUNT} patch(es) applied")

if(APORIA_PATCH_TOUCHED_HEADERS)
    message(WARNING
        "[aporia-patches] a patch touches PUBLIC headers (include/ or "
        "extern/Aporia-API/). The engine DLL and every host target are built "
        "from the same staged copy, so this is consistent — but it is an ABI "
        "fork: any previously built host binary MUST be rebuilt.")
endif()
