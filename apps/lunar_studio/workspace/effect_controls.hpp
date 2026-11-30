#pragma once

class QWidget;
class QString;
class StudioSession;

QWidget* makeEffectControls(StudioSession& session);
bool applyStudioEffect(StudioSession& session, const QString& effectId);
