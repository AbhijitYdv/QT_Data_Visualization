# QT_Data_Visualization (DataScope)

A C++/Qt desktop dashboard. It imports a data file, shows it as charts, a
table and summary cards, and exports the result as PNGs or a PDF report.
Every chart is a plugin that the app loads at runtime, so a new chart can be
added without changing the core app.

New to the project? Start with [docs/onboarding.md](docs/onboarding.md).
Infrastructure notes: [docs/infrastructure.md](docs/infrastructure.md).

## Features

- **Import:** CSV / TSV / TXT, Excel (.xlsx), JSON, JSON Lines, GeoJSON, SQLite and XML.
  Column types (text, number, date) are detected automatically; ambiguous
  dates are read as US month/day. Recently opened datasets are listed.
- **Charts (plugins):** line, area, scatter, bar, histogram, pie and a US map
  (lower 48), plus a data table and summary cards.
- **Interaction:** pick the X / Y / filter columns in the sidebar, hover any
  chart for details, and click a pie slice or a labelled map marker to filter
  the dashboard (click again to clear).
- **Export:** the current dashboard or any chosen charts, as per-chart PNGs
  (2x resolution, zipped) or a PDF report with a five-number summary.

## Build and run

Requirements: Qt 6.8 or newer (6.9 recommended) with Qt Charts, Qt Quick
Timeline and Qt Shader Tools; CMake 3.21+; a C++17 compiler (Xcode command
line tools on macOS, MSVC 2022 on Windows).

1. In Qt Creator, open the **root** `CMakeLists.txt` (not the one in
   `DesignLayout/`).
2. Pick a Qt 6.8+ kit, build and run `DesignLayoutApp`.
3. Tests: `ctest --test-dir <build folder> --output-on-failure`
   (11 suites; sample data lives in `samples/`).

Command line:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## Project layout

```
CMakeLists.txt              entry point (forwards to DesignLayout/)
samples/                    test and demo datasets
docs/                       onboarding, infrastructure, original class plan
DesignLayout/
  App/
    main.cpp                creates the controller, plugin manager and exporter
    graphcontroller.*       loaded dataset, column picks, filter, history
    datasethistory.*        recently opened datasets
    parsers/                file formats -> GraphTable (+ tests)
    chartdata/              DatasetTableModel and chart calculations (+ tests)
    stats/                  per-column statistics for the PDF summary
    usmap/                  US map projection, outlines, lat/lon detection (+ tests)
    plugins/                plugin API: IVisualizationPlugin, PluginManager (+ tests)
    export/                 Exporter: PNG zip and PDF report (+ tests)
  DesignLayoutContent/      the QML UI (Main.ui.qml, sidebar, cards, export UI)
  plugins/                  one folder per chart plugin, plus common/ shared code
  cmake/DataScopePlugin.cmake   datascope_add_plugin() helper
  third_party/miniz/        zip library used by the PNG export
  Generated/                Qt Design Studio 3D support (kept for later)
```

## How it fits together

```
file -> parsers -> GraphTable -> GraphController --(filtered rows)--> DatasetTableModel
                                                                         |
                    PluginManager loads plugins/*  <----------------------+
                    each plugin: backend (C++ calculations) + QML view
                    PluginView.qml shows each one inside a DashboardCard
                                                                         |
                    Exporter <- card images (ExportStage) -> PNG zip / PDF
```

- **GraphController** owns the dataset. It applies the filter and exposes two
  models: the filtered rows (`tableModel`) and all rows (`allRowsModel`).
- **Plugins** implement `IVisualizationPlugin`: `metadata()`,
  `canVisualize(model)`, `qmlSource()`, `createBackend(model)` and
  `defaultConfig()`. `PluginManager` finds them in the app's `plugins/`
  folder with `QPluginLoader`; a broken plugin is skipped with a warning.
- Plugins are built with hidden symbol visibility, so shared classes (such
  as the XY backend) don't clash between libraries on macOS.

## Adding a chart plugin

1. Create `DesignLayout/plugins/<name>/` with a plugin class (a `QObject`
   implementing `IVisualizationPlugin`, with `Q_PLUGIN_METADATA` and
   `Q_INTERFACES`), a backend for the calculations and a QML view. The bar
   chart is the simplest example to copy.
2. Add a `CMakeLists.txt` that calls `datascope_add_plugin()`, and add the
   folder in `DesignLayout/plugins/CMakeLists.txt`.
3. Rebuild. The chart is picked up at startup; the core app doesn't change.

Optional hooks in the QML view: `options` + `optionChanged(key, value)`
(view settings such as log scale or sort),
`printTheme` (light colours for exports), `exporting` (hide controls while
captured) and `filterRequested(column, value)` (click to filter).
