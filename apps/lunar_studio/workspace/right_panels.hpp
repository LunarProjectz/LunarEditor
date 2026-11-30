#pragma once

class QLineEdit;
class QWidget;
class StudioSession;

QWidget* makePropertiesPanel(StudioSession& session);
QWidget* makePreviewPanel(StudioSession& session);
QWidget* makeAlignPanel(StudioSession& session);
QWidget* makeInfoPanel(StudioSession& session);
QWidget* makeEffectsPresetsPanel(StudioSession& session, QLineEdit*& searchOut);
