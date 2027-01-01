# One executable per subject, each registered with CTest. Test names are for
# the CASE, not the function: a named red test is evidence, a design note is
# not.
#
# NEGATIVE CHECKS, 2026-11-11 (each property broken on purpose, test seen red,
# then restored):
#   - a Qt include added to analysis/Version.h: red, but caught FIRST by
#     ms_analysis's own compile (its sources include the header and it has no
#     Qt path), so this test is the second guard for that header, and the
#     first only for a future header no ms_analysis source includes;
#   - Qt6::Core added to ms_analysis's link line: configure refuses
#     (src/CMakeLists.txt guard);
#   - empty engine version, wrong CLI version: each turned its own test red;
#   - window title without the subtitle, empty state without "release 0.1",
#     chart widget hidden: each turned main_window_walkthrough red.
#
# NEGATIVE CHECKS, 2026-11-12, Phase 1:
#   - engine and importer tests were written first and seen red against
#     stubs (12 of 14 primitive cases, all tension and import cases);
#   - profiles_and_results_documents was written after its code, so each
#     property was broken instead: primitive check removed, rounding
#     truncating, every parameter treated as confirmed, a missing result
#     written as 0, a user profile left unlabelled, the profile's modulus
#     window ignored. Each turned at least one case red.
#   - TENSTAND: the profile's yield rule loosened (max_plastic 0.005 under
#     the first rule) turned 6 comparisons red (false yield points on 38, 46,
#     63); the modulus window widened to 0.10..0.80 turned 5 red (Rp on 17,
#     22, 42).
#   - BAM S355 was red before it was green: under the first yield rule
#     (max_plastic 0.001, tuned on TENSTAND alone) no specimen's ReH was
#     found. The rule was re-measured on both datasets (Tension.h).
#   - the CLI refusals are each checked twice (message, and WILL_FAIL for
#     the exit code), since a crash also exits non-zero.
#   - Phase 2: specimen_geometry_and_json, test_record_written_and_opened
#     and analysis_session_guides_and_analyses were written first and seen
#     red against stubs (8 of 9, abort, 12 of 12). Then one real defect
#     caught: a notice capitalised its leading path ("Results/...").
#   - report_carries_results_conformity_and_provenance: written first, red
#     against a stub (5 of 6; the no-dashes case passes on an empty page).
#   - main_window_walkthrough, Phase 2: first run red on its own (no
#     procedure named "ISO 6892-1" was offered: the list showed only
#     titles, a real UX defect, fixed). Then broken on purpose, each red:
#     chart left out of the HTML report; gauge length edits not read;
#     conformity not stated; the unlisted-files button never shown.
#   - gui_reports_its_version_without_a_display: the build id dropped from
#     the output turned it red.
#   NOT exercised: the chart's render-size assertion was not separately
#   broken (no clean way to deny the widget a GL context in the test); it
#   rests on VTK reporting zero size without one.
#
# NEGATIVE CHECKS, 2026-11-13, Phase 3:
#   - compression_and_bending_models: red against stubs (abort on the
#     first missing factor). One fixture defect then found: the foam's
#     maximum was too flat to resolve at the file's 9 decimals (fixed in
#     make_modes.py, which says why).
#   - import_machine_exports, Phase 3 cases: red against the old importer
#     (abort: no spaced preamble, no tiered displacement names).
#   - profiles_and_results_documents, Phase 3 cases: written before the
#     loader but not run red alone (the new fields did not compile yet), so
#     broken instead: deflection_per_thickness dropped, red here and in
#     the session's ISO 178 case; unknown validity quantities accepted, red.
#   - analysis_session_guides_and_analyses: the compliance case was first
#     red for a test-setup reason (table too stiff to move Ef by 1 %, and
#     too short for the four-point beam); the code was right.
#   - braunschweig_14125_agrees_with_testxpert: deflection read at
#     mid-span, 138 of 161 red; modulus window to 0.30 %, 67 red; an
#     exclusion whose reason no longer held, refused.
#   - main_window_walkthrough, Phase 3: the "Deflection unit" label left
#     as "Extension unit", red; the loading span not read, red. The
#     panel-width check was red on first run (389 px needed, 378 shown,
#     and 415 in bending): a real defect, fixed.
#   - chart_regions_labels_notes_and_modulus_window: red against stubs
#     (10 of 10) before the code. Then the sanitizer build found a use after
#     free in three of its own cases (a pointer into a temporary vector),
#     fixed in the test.
#   - main_window_walkthrough, figures: green on first run, so broken on
#     purpose: the dragged edge not reported (red); SVG text as outlines
#     (red); the report's chart rasterised (red: an image in the PDF);
#     the SVG post-processing removed (red: clipped transformed group).
#     Looking at the exported SVG found what no assertion had: VTK 9.5's
#     exporter clips the plots away in spec-following renderers, stretches
#     strokes and markers, names a different font, writes text anchors SVG
#     lacks and angles of the wrong sign. Each is rewritten in
#     ChartExport.cpp and guarded by an assertion on the SVG.
#
# NEGATIVE CHECKS, 2026-11-13, Phase 4:
#   - exports_for_freecad_calculix_and_paraview (now ..._and_vtk): the hardening-curve cases
#     red against stubs (6 of 6) before the code.
#   - pmd_jsonld_uses_only_terms_of_the_released_ontologies: red when one
#     IRI in the export was changed.
#   - paraview_opens_a_record_and_refuses_a_changed_one: red with the
#     plugin's SHA-256 check switched off.
#   - reference_curves_from_plottracer: a gap read as a zero instead of
#     left out, red (a_reference_curve_is_read_in_si_without_its_gaps).
#   NOT recorded: a deliberate break of
#   freecad_loads_the_card_and_calculix_runs_the_yield_points.
#
# NEGATIVE CHECKS, 2026-11-13, machine exports (Instron):
#   - import_machine_exports, 7 Instron cases: written first, red against
#     stubs (each for its own reason: no results table, keys behind a
#     section prefix, unit before value, units in names, Italian names).
#   - analysis_session_guides_and_analyses, 3 cases (area from the results
#     table and the mismatch note, area behind a prefix, source_results):
#     red against stubs. report_carries_results_conformity_and_provenance,
#     the file's own results section: red against the stub.
#   - main_window_walkthrough, Instron case: written after the code, so
#     broken instead: the window's section for the file's own results
#     switched off, red.
#   Considered and rejected as validation: Bluehill's tensile strength on
#   six composite specimens (tests/fixtures/instron/SOURCE.md says why).
#
# NEGATIVE CHECKS, 2026-11-13, machine exports (MTS):
#   - import_machine_exports, 5 MTS cases: written first; the run aborted
#     at the chunked 793 case (read only to row 1024), so the four after it
#     were not seen red then. Then each fix undone on its own, test_import
#     run, restored:
#       no 793 reader, or only the first block joined: the chunked case red
#       (out of range at row 1025);
#       the second acquisition dropped: the German 793 case red;
#       "Key: value" lines not read: all three TestSuite cases red;
#       set points kept as force candidates: the German 793 case red;
#       French "allongement" unknown: the French case red (2 candidates);
#       "LVDT" and "Weg" unknown: both 793 cases red.
#     The decimal-comma TestSuite case has no fix of its own: its comma and
#     exponents were read before; it is red only on its "Test: ..." line.
#   Did not catch: stripping a byte order mark, because Qt's UTF-8
#   decoder already drops it; the strip was dead code and was removed.
#
# NEGATIVE CHECKS, 2026-11-13, machine exports (Shimadzu):
#   - import_machine_exports, 3 Shimadzu cases written first and seen red
#     (Shift-JIS, side by side, one name twice);
#     a_file_of_one_specimen_names_none is a guard and passed before.
#   - analysis_session_guides_and_analyses (the side-by-side case), the two
#     cli_*specimen* tests: written after the code; broken instead, below.
#   - main_window_walkthrough, side-by-side case: written first, red (no
#     specimen list).
#   Each fix then undone on its own, the test run, restored:
#     no Shift-JIS, no NFKC matching, or the trailing empty column kept:
#       the Japanese case red;
#     Shift-JIS taken without a lead byte of 0x81 to 0x9F: the French
#       PU-foam case red (that Latin-1 file was read as Japanese);
#     no side-by-side reading, or the empty rows below a specimen kept:
#       the side-by-side case red;
#     a repeated name counted twice: the one-name-twice case red;
#     no specimen step: the session case and cli_asks_which_specimen red;
#     the record not keeping the specimen, or reopening ignoring it: the
#       session case red;
#     the window listing a repeated name twice, or hiding the specimen
#       list: the walkthrough case red.

# NEGATIVE CHECKS, 2026-12-16, the curve as CSV (exports-v1 section 3a):
#   - test_exports' four curve CSV cases and cli_writes_the_curve_as_csv:
#     written first, red against a stub that wrote nothing (4 of 4) and
#     against a ms-analyze without --curve-csv.
#   - main_window_walkthrough: red before the menu item existed.
#   Then each part broken in turn, and put back:
#   - not-a-number written as "0": red, a_sample_with_no_stress_or_strain_
#     is_an_empty_cell_and_keeps_its_row.
#   - a row dropped where stress or strain is not finite: red, the same case
#     (the row count).
#   - the machine's time never written: red, the_curve_csv_holds_every_
#     sample_in_si_and_for_plotting. Always written: red, the_curve_csv_has_
#     no_time_column_when_the_machine_gave_none.
#   - the "MatterSense" provenance line removed: red, the_curve_csv_says_where_
#     it_came_from_and_what_was_found.
#   - the SI columns at 8 digits instead of round-trip: red, both the SI
#     case (exact read-back) and the empty-cell case.
# NEGATIVE CHECKS, 2026-12-16, the CSV style as a preference (File > Options):
#   - test_exports' four style cases, test_preferences (6 of 7; the no-file
#     case passes against a stub, which is its point), the two CLI style
#     cases and the walkthrough's three Options cases: written first, red.
#     (The first run of the semicolon case also caught a real fault: the
#     "# " description used semicolons, which split it across cells.)
#   Then each part broken in turn, and put back:
#   - the comma between columns left on offer with a decimal comma, the
#     export ignoring the preference, a damaged file not said on screen:
#     each red, main_window_walkthrough.
#   - a newer preferences version accepted, the separator and decimal
#     swapped on load: each red, preferences_kept_between_sessions.
#   - the decimal comma not written, a comma always between columns: each
#     red, exports_for_freecad_calculix_and_vtk.
# NEGATIVE CHECKS, 2026-12-16, results.csv in the chosen style
# (results-v1 section 3, ms-analyze --csv):
#   - test_profiles_results' three style cases and
#     cli_writes_results_csv_with_semicolons_and_decimal_commas: written
#     first, red against a resultsCsv that took the style and ignored it.
#   - FOUND ON THE WAY: a semicolon in a PASS_REGULAR_EXPRESSION is a CMake
#     list separator, so the pattern was split into fragments and any one
#     matching passed. Both semicolon CLI cases passed against code writing
#     commas. Written [;] now; with --csv-separator tab the curve case goes
#     red, as it did not before.
#   Then each part broken in turn, and put back:
#   - quoted on a comma rather than on the separator, the reported value
#     or the SI value left with its point, the header always joined by a
#     comma: each red, profiles_and_results_documents and the CLI case.
#   - ms-analyze not passing the style: red, the CLI case.
#   - a refused style (a comma for both) written anyway: red,
#     results_csv_in_a_refused_style_is_not_written.
# The ParaView record reader (tools/paraview/) and its flatpak test,
# paraview_opens_a_record_and_refuses_a_changed_one, were removed the same
# day (David): nobody opens testing-machine data in ParaView. The curve's
# .vtp stays, read back with VTK in exports_for_freecad_calculix_and_vtk.

# NEGATIVE CHECKS, 2026-12-30, the window in GridForge's layout:
#   - main_window_walkthrough, the five layout cases: written first, red
#     against the old window (no tree). Then each part broken in turn, and
#     put back, each turning only its own case red: the zoom not kept when
#     the modulus window moves; a written file not named in Messages;
#     Properties always pulled to the next step; icons drawn empty.
#   - Seen red on the way: "Opened ..." shown over the next step in the
#     status bar; Properties not following a file opened from another page.
#   - Every field outlined instead of one (Fusion keeps a drawn list as a
#     picture for all of its size): found by looking at a screenshot, not by
#     a test, since the test asked the property. It counts pixels now, and
#     was seen red.
#   - "sec" as a time unit shown as "Choose...": the assertion was added
#     with the fix; it was not seen red on its own.

#   - One real steel and one real foam (the site's pictures): written
#     first, red four times in turn, each before its fix: Rm in the legend
#     with no place on the curve; one strength's label over another's; the
#     specimen panel wider than its dock in compression; that panel
#     scrolling over nothing. The last passed at first while a screenshot
#     showed the scroll bar: it looked before the panel had settled.

# NEGATIVE CHECKS, 2026-12-31, the first runs on Windows and macOS:
#   - the_window_goes_away_while_a_field_is_being_typed_in: both systems
#     crashed in another case on the same fault. The test passes on Linux
#     without the fix in a plain build; in the sanitized one it was seen red
#     (tools/sanitize.sh, and CI's sanitized job, are what guard it here).

# --- The engine stands alone ------------------------------------------------
# Every public header of ms_analysis, included into one translation unit and
# compiled with ONLY ms_analysis's own include path and link line: Eigen, no
# Qt, no VTK. A header that reaches for Qt fails to compile here, which the
# configure-time guard in src/CMakeLists.txt cannot see.
file(GLOB MS_ANALYSIS_HEADERS CONFIGURE_DEPENDS
     ${CMAKE_SOURCE_DIR}/src/analysis/*.h)
set(ms_headers_tu "${CMAKE_CURRENT_BINARY_DIR}/analysis_headers_tu.cpp")
set(ms_headers_body "// Generated: every ms_analysis header, nothing else.\n")
foreach(h IN LISTS MS_ANALYSIS_HEADERS)
    string(APPEND ms_headers_body "#include \"${h}\"\n")
endforeach()
string(APPEND ms_headers_body
    "#include <cstdio>\n"
    "int main() { const char *v = ms::analysis::version();\n"
    "  if (!v || !*v) { std::puts(\"empty engine version\"); return 1; }\n"
    "  std::printf(\"ms_analysis %s, built with no Qt\\n\", v); return 0; }\n")
file(GENERATE OUTPUT ${ms_headers_tu} CONTENT "${ms_headers_body}")
add_executable(test_analysis_stands_alone ${ms_headers_tu})
target_link_libraries(test_analysis_stands_alone PRIVATE ms_analysis)
add_test(NAME analysis_headers_compile_without_qt
         COMMAND test_analysis_stands_alone)

# --- The engine's primitives and the tension model ---------------------------
# Built with ms_analysis's own dependencies only (tests/check.h, no Qt), so
# the engine's tests prove it stands alone too.
add_executable(test_primitives test_primitives.cpp)
target_link_libraries(test_primitives PRIVATE ms_analysis)
add_test(NAME engine_primitives COMMAND test_primitives)

add_executable(test_statistics test_statistics.cpp)
target_link_libraries(test_statistics PRIVATE ms_analysis)
add_test(NAME engine_statistics_and_energy COMMAND test_statistics)

add_executable(test_tension_synthetic test_tension_synthetic.cpp)
target_link_libraries(test_tension_synthetic PRIVATE ms_analysis)
target_compile_definitions(test_tension_synthetic PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME tension_on_synthetic_curves COMMAND test_tension_synthetic)

add_executable(test_curve test_curve.cpp)
target_link_libraries(test_curve PRIVATE ms_analysis)
target_compile_definitions(test_curve PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME compression_and_bending_models COMMAND test_curve)

# --- Reading machine exports (ms_core) ---------------------------------------
add_executable(test_import test_import.cpp)
target_link_libraries(test_import PRIVATE ms_core)
target_compile_definitions(test_import PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME import_machine_exports COMMAND test_import)

# --- Profiles in, results documents out (ms_core) ----------------------------
add_executable(test_profiles_results test_profiles_results.cpp)
target_link_libraries(test_profiles_results PRIVATE ms_core)
target_compile_definitions(test_profiles_results PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME profiles_and_results_documents COMMAND test_profiles_results)

# --- The specimen and the test record (ms_core) ------------------------------
add_executable(test_specimen test_specimen.cpp)
target_link_libraries(test_specimen PRIVATE ms_core)
add_test(NAME specimen_geometry_and_json COMMAND test_specimen)

add_executable(test_record test_record.cpp)
target_link_libraries(test_record PRIVATE ms_core)
target_compile_definitions(test_record PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME test_record_written_and_opened COMMAND test_record)

# --- What the chart shows besides the curve (ms_core) -----------------------
add_executable(test_annotations test_annotations.cpp)
target_link_libraries(test_annotations PRIVATE ms_core)
target_compile_definitions(test_annotations PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME chart_regions_labels_notes_and_modulus_window COMMAND test_annotations)

# --- Exports for FreeCAD, CalculiX, VTK and CSV (ms_core) --------------------
# The .vtp is read back with VTK's XML reader, as GridForge and PyVista do.
add_executable(test_exports test_exports.cpp)
target_link_libraries(test_exports PRIVATE ms_core VTK::IOXML VTK::CommonDataModel)
target_compile_definitions(test_exports PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME exports_for_freecad_calculix_and_vtk COMMAND test_exports)

# --- The material card (ms_core) ---------------------------------------------
# NEGATIVE CHECKS, 2026-12-31. Broken one at a time in MaterialCard.cpp, each
# red in the case named for it: density in the CalculiX file by a factor of a
# thousand; Poisson's ratio allowed to 0.6; the shear correction halved; the
# opened card's own comments dropped; an old plastic curve left beside a card
# that has none; a value changed in only one of the two models that hold it;
# the card's name replaced by a test's; mPa*s written as FreeCAD cannot read.
# The last was found by freecad_and_calculix_take_every_unit_of_a_typed_card.
# The window's cases were written with the window, not seen red first, except
# the notice that stayed after its value was put right (seen on a picture).
# exports: the curve that ends with the strain was red before the change.
add_executable(test_material_card test_material_card.cpp)
target_link_libraries(test_material_card PRIVATE ms_core)
target_compile_definitions(test_material_card PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME a_material_card_is_typed_taken_from_tests_and_read_back COMMAND test_material_card)

# --- DMTA: real instrument exports, the glass transition, the card ----------
# Negative checks (2026-12-31), each caught by the case named for it: rad/s
# taken as Hz, kelvin kept, the melted end's noise kept, damping not halved,
# the shear relation's sign, the inflection read off the loss modulus (not
# caught at first: the made curve had both at one temperature).
add_executable(test_dmta test_dmta.cpp)
target_link_libraries(test_dmta PRIVATE ms_core)
target_compile_definitions(test_dmta PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME dmta_exports_are_read_and_the_glass_transition_found COMMAND test_dmta)

# --- Preferences: how exports are written, kept between sessions ------------
add_executable(test_preferences test_preferences.cpp)
target_link_libraries(test_preferences PRIVATE ms_core)
add_test(NAME preferences_kept_between_sessions COMMAND test_preferences)

# --- Reference curves from PlotTracer (ms_core) -----------------------------
add_executable(test_references test_references.cpp)
target_link_libraries(test_references PRIVATE ms_core)
target_compile_definitions(test_references PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME reference_curves_from_plottracer COMMAND test_references)

# --- Reported values beside ours (ms_core) ---------------------------------
add_executable(test_reported test_reported.cpp)
target_link_libraries(test_reported PRIVATE ms_core)
target_compile_definitions(test_reported PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME reported_values_are_compared_and_differences_explained COMMAND test_reported)

# --- The methods text for a paper (ms_core) --------------------------------
add_executable(test_methods test_methods.cpp)
target_link_libraries(test_methods PRIVATE ms_core)
target_compile_definitions(test_methods PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    MS_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME the_methods_text_says_how_the_test_was_analyzed COMMAND test_methods)

# --- The analysis session behind the window (ms_core) -----------------------
add_executable(test_session test_session.cpp)
target_link_libraries(test_session PRIVATE ms_core)
target_compile_definitions(test_session PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME analysis_session_guides_and_analyses COMMAND test_session)

add_executable(test_report test_report.cpp)
target_link_libraries(test_report PRIVATE ms_core)
target_compile_definitions(test_report PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME report_carries_results_conformity_and_provenance COMMAND test_report)

# --- Validation: NPL TENSTAND (Phase 1 exit criterion) -----------------------
# The 15 Premium Quality files carry no licence statement, so they are not
# committed: a setup test fetches them into the build tree (or the cache
# directory below), pinned by SHA-256. The agreed values are facts from
# NPL's public report and are committed (tests/validation/).
option(MS_VALIDATION_DOWNLOADS "Fetch validation datasets that cannot be committed" ON)
set(MS_VALIDATION_CACHE "${CMAKE_BINARY_DIR}/validation-data" CACHE PATH
    "Where fetched validation datasets are kept between builds")
add_executable(validate_tenstand validate_tenstand.cpp)
target_link_libraries(validate_tenstand PRIVATE ms_core)
if(MS_VALIDATION_DOWNLOADS)
    file(READ ${CMAKE_CURRENT_SOURCE_DIR}/validation/tenstand-agreed.json ms_tenstand_json)
    string(JSON ms_tenstand_url GET "${ms_tenstand_json}" data url)
    string(JSON ms_tenstand_sha GET "${ms_tenstand_json}" data sha256)
    add_test(NAME fetch_tenstand
             COMMAND ${CMAKE_COMMAND} -DURL=${ms_tenstand_url} -DSHA256=${ms_tenstand_sha}
                     -DDEST=${MS_VALIDATION_CACHE}/tenstand
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/validation/fetch.cmake)
    set_tests_properties(fetch_tenstand PROPERTIES FIXTURES_SETUP tenstand)
    add_test(NAME tenstand_within_en10002_annex_a5
             COMMAND validate_tenstand
                     ${CMAKE_CURRENT_SOURCE_DIR}/validation/tenstand-agreed.json
                     ${MS_VALIDATION_CACHE}/tenstand/data
                     ${CMAKE_BINARY_DIR}/tenstand-report.md)
    set_tests_properties(tenstand_within_en10002_annex_a5 PROPERTIES FIXTURES_REQUIRED tenstand)
else()
    message(STATUS "MS_VALIDATION_DOWNLOADS is OFF: the TENSTAND validation is not run")
endif()

# --- Validation: TU Braunschweig ISO 14125 (Phase 3 exit criterion) ---------
# CC BY 4.0, so it could be committed, but the 25 exports are 7.3 MB: they
# are fetched like TENSTAND (the archive pinned by SHA-256), and one file is
# committed as the importer's fixture for testXpert's dialect. testXpert's
# own results for each specimen are committed as transcribed facts.
add_executable(validate_braunschweig_14125 validate_braunschweig_14125.cpp)
target_link_libraries(validate_braunschweig_14125 PRIVATE ms_core)
if(MS_VALIDATION_DOWNLOADS)
    file(READ ${CMAKE_CURRENT_SOURCE_DIR}/validation/braunschweig-14125-agreed.json ms_bs_json)
    string(JSON ms_bs_url GET "${ms_bs_json}" data url)
    string(JSON ms_bs_sha GET "${ms_bs_json}" data sha256)
    add_test(NAME fetch_braunschweig_14125
             COMMAND ${CMAKE_COMMAND} -DURL=${ms_bs_url} -DSHA256=${ms_bs_sha}
                     -DDEST=${MS_VALIDATION_CACHE}/braunschweig-14125
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/validation/fetch.cmake)
    set_tests_properties(fetch_braunschweig_14125 PROPERTIES FIXTURES_SETUP braunschweig)
    add_test(NAME braunschweig_14125_agrees_with_testxpert
             COMMAND validate_braunschweig_14125
                     ${CMAKE_CURRENT_SOURCE_DIR}/validation/braunschweig-14125-agreed.json
                     ${MS_VALIDATION_CACHE}/braunschweig-14125/data
                     ${CMAKE_BINARY_DIR}/braunschweig-14125-report.md)
    set_tests_properties(braunschweig_14125_agrees_with_testxpert PROPERTIES
        FIXTURES_REQUIRED braunschweig)
endif()

# --- The PMD JSON-LD names only what the released ontologies define --------
# PMDco 3.1.2 and TTO 3.0.0 (CC BY 4.0), fetched as released, pinned by
# SHA-256; a generated export's every class and property must be in them.
find_package(Python3 COMPONENTS Interpreter)
if(MS_VALIDATION_DOWNLOADS AND Python3_Interpreter_FOUND)
    set(ms_pmd ${MS_VALIDATION_CACHE}/pmd)
    add_test(NAME fetch_pmd_ontologies
             COMMAND ${CMAKE_COMMAND}
                     -DURL=https://raw.githubusercontent.com/materialdigital/core-ontology/v3.1.2/pmdco-full.ttl
                     -DSHA256=bd5093e354c553b0fcca264c78d7048660ccd443637e1933cd7b6cffe779a862
                     -DDEST=${ms_pmd}/pmdco-3.1.2-full.ttl
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/validation/fetch_file.cmake)
    add_test(NAME fetch_tto_ontology
             COMMAND ${CMAKE_COMMAND}
                     -DURL=https://raw.githubusercontent.com/materialdigital/tensile-test-ontology/v3.0.0/tto-full.ttl
                     -DSHA256=27fb9a790fca56c472ce65da1053438101145e765e7c75076d549bb1852d28ae
                     -DDEST=${ms_pmd}/tto-3.0.0-full.ttl
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/validation/fetch_file.cmake)
    set_tests_properties(fetch_pmd_ontologies fetch_tto_ontology PROPERTIES FIXTURES_SETUP pmd)
    add_test(NAME pmd_export_writes_pmd_jsonld
             COMMAND ms-analyze --profile iso-6892-1-2019 --area "120.64 mm2"
                     --gauge-length "50 mm" --pmd ${CMAKE_BINARY_DIR}/pmd-export.jsonld
                     ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/synthetic/discontinuous.csv)
    set_tests_properties(pmd_export_writes_pmd_jsonld PROPERTIES FIXTURES_SETUP pmd_export)
    add_test(NAME pmd_jsonld_uses_only_terms_of_the_released_ontologies
             COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/validation/check_pmd_iris.py
                     ${CMAKE_BINARY_DIR}/pmd-export.jsonld
                     ${ms_pmd}/pmdco-3.1.2-full.ttl ${ms_pmd}/tto-3.0.0-full.ttl)
    set_tests_properties(pmd_jsonld_uses_only_terms_of_the_released_ontologies
                         PROPERTIES FIXTURES_REQUIRED "pmd;pmd_export")
endif()

# --- Validation: BAM S355 (committed, CC BY 4.0) -----------------------------
add_executable(validate_bam_s355 validate_bam_s355.cpp)
target_link_libraries(validate_bam_s355 PRIVATE ms_core)
target_compile_definitions(validate_bam_s355 PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME bam_s355_matches_reported_results COMMAND validate_bam_s355)

# --- FreeCAD and CalculiX take MatterSense's exports (Phase 4 exit) -------------
# Runs only where FreeCAD's flatpak is installed (not in CI): an external
# program cannot be a dependency of the suite, but where it is present the
# check is real, end to end.
find_program(MS_FLATPAK flatpak)
set(ms_have_freecad FALSE)
if(MS_FLATPAK)
    execute_process(COMMAND ${MS_FLATPAK} info org.freecad.FreeCAD
                    RESULT_VARIABLE ms_fc_rc OUTPUT_QUIET ERROR_QUIET)
    if(ms_fc_rc EQUAL 0)
        set(ms_have_freecad TRUE)
    endif()
endif()
if(ms_have_freecad)
    add_test(NAME freecad_loads_the_card_and_calculix_runs_the_yield_points
             COMMAND ${CMAKE_COMMAND}
                     -DMS_ANALYSE=$<TARGET_FILE:ms-analyze>
                     -DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/synthetic/ro-continuous.csv
                     -DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/freecad/check_exports.py
                     -DWORK=${CMAKE_BINARY_DIR}/freecad-check
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/freecad/run_check.cmake)
    set_tests_properties(freecad_loads_the_card_and_calculix_runs_the_yield_points
                         PROPERTIES TIMEOUT 900)
    add_test(NAME freecad_and_calculix_take_every_unit_of_a_typed_card
             COMMAND ${CMAKE_COMMAND}
                     -DWRITER=$<TARGET_FILE:test_material_card>
                     -DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/freecad/check_card.py
                     -DWORK=${CMAKE_BINARY_DIR}/freecad-card-check
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/freecad/run_card_check.cmake)
    set_tests_properties(freecad_and_calculix_take_every_unit_of_a_typed_card
                         PROPERTIES TIMEOUT 900)
else()
    message(STATUS "FreeCAD (flatpak org.freecad.FreeCAD) not found: the FreeCAD and "
                   "CalculiX export check is not run")
endif()

# --- The command line says what it is and what it cannot do yet -------------
add_test(NAME cli_reports_its_version
         COMMAND ms-analyze --version)
set_tests_properties(cli_reports_its_version PROPERTIES
    PASS_REGULAR_EXPRESSION "^ms-analyze ${PROJECT_VERSION}")

# The man pages are made from --help (tools/make-man.py), and of this version.
# Negative check, 2026-12-31: red before ms-analyze.1 was written.
if(UNIX AND NOT APPLE AND Python3_Interpreter_FOUND)
    add_test(NAME man_pages_say_what_the_program_says
             COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/make-man.py
                     $<TARGET_FILE:ms-analyze> --check)
endif()

# The window's program answers --version with no display (packaging needs it).
add_test(NAME gui_reports_its_version_without_a_display COMMAND MatterSense --version)
set_tests_properties(gui_reports_its_version_without_a_display PROPERTIES
    PASS_REGULAR_EXPRESSION "^MatterSense ${PROJECT_VERSION} \\(build "
    ENVIRONMENT "DISPLAY=;WAYLAND_DISPLAY=;QT_QPA_PLATFORM=")

# The analysis from the command line, on a committed synthetic curve with a
# known answer (Rp0.2 = 300 MPa exactly, Rm = 500 MPa).
set(MS_SYN ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/synthetic)
add_test(NAME cli_analyses_a_file_with_a_shipped_profile
         COMMAND ms-analyze --profile iso-6892-1-2019 --area "78.54 mm2"
                 --gauge-length "50 mm" ${MS_SYN}/ro-continuous.csv)
set_tests_properties(cli_analyses_a_file_with_a_shipped_profile PROPERTIES
    PASS_REGULAR_EXPRESSION "Rp0\\.2 +300 MPa .*Rm +500 MPa")

# Conformity is said on screen, not only in the file (tenet 9).
add_test(NAME cli_says_the_results_are_aligned_not_to_standard
         COMMAND ms-analyze --profile iso-6892-1-2019 --area "78.54 mm2"
                 --gauge-length "50 mm" ${MS_SYN}/ro-continuous.csv)
set_tests_properties(cli_says_the_results_are_aligned_not_to_standard PROPERTIES
    PASS_REGULAR_EXPRESSION "Conformity: ALIGNED.*force calibration")

add_test(NAME cli_writes_results_json_to_standard_output
         COMMAND ms-analyze --profile iso-527-1-2019 --area "40 mm2"
                 --gauge-length "75 mm" --json - ${MS_SYN}/polymer.csv)
set_tests_properties(cli_writes_results_json_to_standard_output PROPERTIES
    PASS_REGULAR_EXPRESSION "\"format\": \"mattersense-results\".*\"id\": \"Et\"")

# The analysed curve as CSV (exports-v1 section 3a), on standard output: the
# provenance lines, then the header with the machine's time, then samples.
add_test(NAME cli_writes_the_curve_as_csv
         COMMAND ms-analyze --profile iso-6892-1-2019 --area "78.54 mm2" --gauge-length "50 mm"
                 --curve-csv - ${MS_SYN}/ro-continuous.csv)
set_tests_properties(cli_writes_the_curve_as_csv PROPERTIES
    PASS_REGULAR_EXPRESSION "^# MatterSense [^\n]*ro-continuous\.csv.*\nstrain,stress_Pa,force_N,strain_percent,stress_MPa,t_source_s\n0,0,0,0,0,0\n"
    FAIL_REGULAR_EXPRESSION "Profile:  ")

# The CSV style from the command line (exports-v1 section 3a): the window's
# preference is not read here, so a script writes the same file on every
# machine. A comma for both is refused, and says why.
add_test(NAME cli_writes_the_curve_csv_with_semicolons_and_decimal_commas
         COMMAND ms-analyze --profile iso-6892-1-2019 --area "78.54 mm2" --gauge-length "50 mm"
                 --csv-separator semicolon --csv-decimal comma
                 --curve-csv - ${MS_SYN}/ro-continuous.csv)
set_tests_properties(cli_writes_the_curve_csv_with_semicolons_and_decimal_commas PROPERTIES
    PASS_REGULAR_EXPRESSION "\nstrain[;]stress_Pa[;]force_N[;]strain_percent[;]stress_MPa[;]t_source_s\n0[;]0[;]0[;]0[;]0[;]0\n2,4999999999999998e-06[;]499999,99999999994[;]39,269999999999996[;]0,00025[;]0,5[;]0,05\n")
add_test(NAME cli_writes_results_csv_with_semicolons_and_decimal_commas
         COMMAND ms-analyze --profile iso-6892-1-2019 --area "78.54 mm2" --gauge-length "50 mm"
                 --csv-separator semicolon --csv-decimal comma
                 --csv - ${MS_SYN}/ro-continuous.csv)
set_tests_properties(cli_writes_results_csv_with_semicolons_and_decimal_commas PROPERTIES
    PASS_REGULAR_EXPRESSION "^id[;]symbol[;]status[;]value[;]unit[;]reported_value[;]reported_unit[;]u[;]k[;]conformity[;]reason\nE[;]E[;]determined[;]199946094849[;]Pa[;]199,9[;]GPa[;][;][;]aligned[;]\n.*\nAgt[;]A_gt[;]determined[;]0,33326350919[;]1[;]33,5[;]%[;][;][;]aligned[;]\n")
add_test(NAME cli_refuses_a_comma_for_decimals_and_columns
         COMMAND ms-analyze --profile iso-6892-1-2019 --area "78.54 mm2" --gauge-length "50 mm"
                 --csv-decimal comma --curve-csv - ${MS_SYN}/ro-continuous.csv)
set_tests_properties(cli_refuses_a_comma_for_decimals_and_columns PROPERTIES
    PASS_REGULAR_EXPRESSION "semicolon or a tab between columns")
add_test(NAME cli_refuses_a_comma_for_decimals_and_columns_exits_non_zero
         COMMAND ms-analyze --profile iso-6892-1-2019 --area "78.54 mm2" --gauge-length "50 mm"
                 --csv-decimal comma --curve-csv - ${MS_SYN}/ro-continuous.csv)
set_tests_properties(cli_refuses_a_comma_for_decimals_and_columns_exits_non_zero PROPERTIES WILL_FAIL TRUE)

# ms-analyze --record writes a record a reader can open: its manifest lists
# the curve as .vtp.
add_test(NAME cli_saves_a_record
         COMMAND ${CMAKE_COMMAND} -E rm -rf ${CMAKE_BINARY_DIR}/cli-record)
add_test(NAME cli_saves_a_record_with_its_curve
         COMMAND ms-analyze --profile iso-6892-1-2019 --area "78.54 mm2" --gauge-length "50 mm"
                 --record ${CMAKE_BINARY_DIR}/cli-record ${MS_SYN}/ro-continuous.csv)
add_test(NAME cli_record_manifest_lists_the_curve
         COMMAND ${CMAKE_COMMAND} -E cat ${CMAKE_BINARY_DIR}/cli-record/manifest.msrec)
set_tests_properties(cli_saves_a_record PROPERTIES FIXTURES_SETUP cli_record_clean)
set_tests_properties(cli_saves_a_record_with_its_curve PROPERTIES
    FIXTURES_REQUIRED cli_record_clean FIXTURES_SETUP cli_record)
set_tests_properties(cli_record_manifest_lists_the_curve PROPERTIES
    FIXTURES_REQUIRED cli_record PASS_REGULAR_EXPRESSION "results/curve\\.vtp")

# The machine's own time travels into the record (test record spec, section
# 4, t_source_s): found by its name, or chosen, or turned off with "none".
add_test(NAME cli_record_keeps_the_machines_time
         COMMAND ${CMAKE_COMMAND} -E cat ${CMAKE_BINARY_DIR}/cli-record/test.json)
set_tests_properties(cli_record_keeps_the_machines_time PROPERTIES
    FIXTURES_REQUIRED cli_record PASS_REGULAR_EXPRESSION "\"time_column\": \"time_s\"")
add_test(NAME cli_record_without_time_clean
         COMMAND ${CMAKE_COMMAND} -E rm -rf ${CMAKE_BINARY_DIR}/cli-record-no-time)
add_test(NAME cli_saves_a_record_with_no_time_column
         COMMAND ms-analyze --profile iso-6892-1-2019 --area "78.54 mm2" --gauge-length "50 mm"
                 --time none --record ${CMAKE_BINARY_DIR}/cli-record-no-time
                 ${MS_SYN}/ro-continuous.csv)
add_test(NAME cli_record_with_no_time_column_says_none
         COMMAND ${CMAKE_COMMAND} -E cat ${CMAKE_BINARY_DIR}/cli-record-no-time/test.json)
set_tests_properties(cli_record_without_time_clean PROPERTIES FIXTURES_SETUP cli_no_time_clean)
set_tests_properties(cli_saves_a_record_with_no_time_column PROPERTIES
    FIXTURES_REQUIRED cli_no_time_clean FIXTURES_SETUP cli_no_time)
set_tests_properties(cli_record_with_no_time_column_says_none PROPERTIES
    FIXTURES_REQUIRED cli_no_time PASS_REGULAR_EXPRESSION "\"timestamps\": \"none\""
    FAIL_REGULAR_EXPRESSION "time_column")
add_test(NAME cli_names_a_time_column_that_is_not_in_the_file
         COMMAND ms-analyze --profile iso-6892-1-2019 --area "78.54 mm2" --gauge-length "50 mm"
                 --time Clock ${MS_SYN}/ro-continuous.csv)
set_tests_properties(cli_names_a_time_column_that_is_not_in_the_file PROPERTIES
    PASS_REGULAR_EXPRESSION "time column \"Clock\" is not in the file")

# PASS_REGULAR_EXPRESSION ignores the exit code, so each refusal is checked
# twice: once for what it says, once (WILL_FAIL) that it exits non-zero.
add_test(NAME cli_without_a_profile_says_which_exist
         COMMAND ms-analyze ${MS_SYN}/polymer.csv)
set_tests_properties(cli_without_a_profile_says_which_exist PROPERTIES
    PASS_REGULAR_EXPRESSION "--profile.*iso-527-1-2019")
add_test(NAME cli_without_a_profile_exits_non_zero
         COMMAND ms-analyze ${MS_SYN}/polymer.csv)
set_tests_properties(cli_without_a_profile_exits_non_zero PROPERTIES WILL_FAIL TRUE)

add_test(NAME cli_without_an_area_names_what_is_missing
         COMMAND ms-analyze --profile iso-527-1-2019 ${MS_SYN}/polymer.csv)
set_tests_properties(cli_without_an_area_names_what_is_missing PROPERTIES
    PASS_REGULAR_EXPRESSION "give --area, or --width and --thickness")
add_test(NAME cli_without_an_area_exits_non_zero
         COMMAND ms-analyze --profile iso-527-1-2019 ${MS_SYN}/polymer.csv)
set_tests_properties(cli_without_an_area_exits_non_zero PROPERTIES WILL_FAIL TRUE)
set(MS_SBS ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/shimadzu/trapezium-side-by-side.csv)
add_test(NAME cli_asks_which_specimen_of_several_in_a_file
         COMMAND ms-analyze --profile iso-527-1-2019 --area "20.4 mm2" ${MS_SBS})
set_tests_properties(cli_asks_which_specimen_of_several_in_a_file PROPERTIES
    PASS_REGULAR_EXPRESSION "give --specimen: .*1- 1, 1- 2, 1- 3")
add_test(NAME cli_analyses_the_named_specimen_of_several
         COMMAND ms-analyze --profile iso-527-1-2019 --area "20.4 mm2" --specimen "1- 3"
                 --extension Strain --json - ${MS_SBS})
set_tests_properties(cli_analyses_the_named_specimen_of_several PROPERTIES
    PASS_REGULAR_EXPRESSION "\"specimen_in_file\": \"1- 3\"")

# --- Walkthrough: the real window -------------------------------------------
add_executable(test_main_window_walkthrough test_main_window_walkthrough.cpp)
target_link_libraries(test_main_window_walkthrough PRIVATE ms_gui Qt6::Test)
target_compile_definitions(test_main_window_walkthrough PRIVATE
    MS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
vtk_module_autoinit(TARGETS test_main_window_walkthrough MODULES ${VTK_LIBRARIES})

# HEADLESS BY CONSTRUCTION, not by how the suite is invoked (SurView's
# lesson): the test shows a real window, so it carries its own private X
# server. It cannot run offscreen: QT_QPA_PLATFORM=offscreen crashes VTK's
# OpenGL widget. -a picks a free display; 24-bit because xvfb-run's default
# depth is too shallow for the GL context.
if(UNIX AND NOT APPLE)
option(MS_TESTS_HEADLESS
       "Run the walkthrough tests on a private X server instead of your desktop" ON)
find_program(MS_XVFB_RUN xvfb-run)
if(MS_TESTS_HEADLESS AND MS_XVFB_RUN)
    # In four parts, side by side under ctest -j, each on an X server of its
    # own (numbered apart: -a looks for a free one and two can find the
    # same). The test counts its cases itself, so every one runs in exactly
    # one part.
    set(MS_WALKTHROUGH_TESTS)
    foreach(part RANGE 1 4)
        math(EXPR display "100 + 50 * ${part}")
        add_test(NAME main_window_walkthrough_${part}_of_4
                 COMMAND ${MS_XVFB_RUN} -a -n ${display} -s "-screen 0 1600x1000x24"
                         $<TARGET_FILE:test_main_window_walkthrough>)
        list(APPEND MS_WALKTHROUGH_TESTS main_window_walkthrough_${part}_of_4)
        set_property(TEST main_window_walkthrough_${part}_of_4 APPEND PROPERTY
            ENVIRONMENT "MS_WALKTHROUGH_PART=${part}/4")
    endforeach()
else()
    if(MS_TESTS_HEADLESS)
        message(WARNING "xvfb-run not found: the walkthrough tests will open "
                        "windows on the current display. Install xvfb.")
    endif()
    add_test(NAME main_window_walkthrough COMMAND test_main_window_walkthrough)
    set(MS_WALKTHROUGH_TESTS main_window_walkthrough)
endif()
# Software GL, so the result does not depend on this machine's graphics card
# (and never touches it); WAYLAND_DISPLAY cleared so Qt uses the X server
# above rather than reaching past it to a compositor.
# A file dialog nobody answers would wait for ever: the timeout ends it.
set_tests_properties(${MS_WALKTHROUGH_TESTS} PROPERTIES TIMEOUT 120)
set_property(TEST ${MS_WALKTHROUGH_TESTS} APPEND PROPERTY
    ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;QT_QPA_PLATFORM=xcb;WAYLAND_DISPLAY=;MS_WALKTHROUGH_XVFB=1")
# The test binary also puts itself under xvfb-run when started any other
# way (ensureHeadless() in the test), so a direct run never reaches the
# desktop either.
else()
    # Windows and macOS (the CI machines) have no X server to hide on: the
    # window opens there.
    add_test(NAME main_window_walkthrough COMMAND test_main_window_walkthrough)
    set_tests_properties(main_window_walkthrough PROPERTIES TIMEOUT 300)
endif()

# A paper names the version it used, so the citation must name this one.
# Negative check (2026-12-31): with version 0.4.0 in the file it fails.
string(REPLACE "." "\\." _version_re "${PROJECT_VERSION}")
add_test(NAME the_citation_names_this_version
    COMMAND ${CMAKE_COMMAND} -E cat ${PROJECT_SOURCE_DIR}/CITATION.cff)
set_tests_properties(the_citation_names_this_version PROPERTIES
    PASS_REGULAR_EXPRESSION "\nversion: \"${_version_re}\"\n")
