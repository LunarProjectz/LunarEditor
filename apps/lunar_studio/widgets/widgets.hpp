#pragma once

class QWidget;
class StudioSession;
QWidget* makePreview(StudioSession& session);
QWidget* makeTimeline(StudioSession& session);

QWidget* makeTimelinePanel(StudioSession& session);
