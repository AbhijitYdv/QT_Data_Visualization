# Heatmap plugin -> heatmap_plugin (.dylib/.so/.dll) in the app's plugin folder.
datascope_add_plugin(heatmap_plugin
    SOURCES   heatmapplugin.cpp heatmapbackend.h heatmapbackend.cpp
    QML_FILES Heatmap.qml
    RESOURCES icon.svg
    LIBRARIES xyplot)
