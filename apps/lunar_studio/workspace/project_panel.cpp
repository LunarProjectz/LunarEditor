#include "project_panel.hpp"
#include "session.hpp"
#include "../ui/icons.hpp"
#include "../ui/tokens.hpp"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidget>

#include <cmath>

namespace {

using namespace lunar;
using namespace lunar::ui;

class MiniPreviewSwatch final : public QWidget {
public:
    explicit MiniPreviewSwatch(QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedSize(54, 54);
    }

    void setCompInfo(int w, int h, bool isComp)
    {
        compW_ = w;
        compH_ = h;
        isComp_ = isComp;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor("#141414"));
        p.setPen(QColor("#252525"));
        p.drawRect(rect().adjusted(0, 0, -1, -1));

        // Miniature aspect-accurate thumbnail emblem centered in dark AE square swatch
        const double aspect = (compW_ > 0 && compH_ > 0) ? static_cast<double>(compW_) / static_cast<double>(compH_) : (16.0 / 9.0);
        int rw = 44;
        int rh = static_cast<int>(std::round(rw / aspect));
        if (rh > 36) {
            rh = 36;
            rw = static_cast<int>(std::round(rh * aspect));
        }
        const QRect box((width() - rw) / 2, (height() - rh) / 2, rw, rh);
        p.fillRect(box, isComp_ ? QColor("#222933") : QColor("#302624"));
        p.setPen(isComp_ ? QColor("#3c526e") : QColor("#5e4743"));
        p.drawRect(box.adjusted(0, 0, -1, -1));
        drawIcon(p, isComp_ ? IconId::Comp : IconId::Footage,
                 QRectF(box.center().x() - 6.5, box.center().y() - 6.5, 13, 13),
                 isComp_ ? kAccentBlue : kTextSecondary);
    }

private:
    int compW_{1920};
    int compH_{1080};
    bool isComp_{true};
};

QString formatDuration(TimeTicks duration, RationalFps fps)
{
    const std::int64_t frames = std::max<std::int64_t>(0, frame_from_ticks(duration, fps));
    const std::int64_t fpsInt = std::max<std::int64_t>(1, static_cast<std::int64_t>(std::llround(fps.value())));
    const std::int64_t ff = frames % fpsInt;
    const std::int64_t totalSec = frames / fpsInt;
    return QString("0:%1:%2:%3")
        .arg((totalSec / 60) % 60, 2, 10, QLatin1Char('0'))
        .arg(totalSec % 60, 2, 10, QLatin1Char('0'))
        .arg(ff, 2, 10, QLatin1Char('0'));
}

} // namespace

QWidget* makeProjectPanel(StudioSession& session)
{
    auto* panel = new QWidget;
    panel->setObjectName("project-panel");
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Top AE 2026 Asset Preview Card (seamless #323232, matching ref5_panel3)
    auto* previewCard = new QWidget(panel);
    previewCard->setObjectName("project-preview-card");
    previewCard->setFixedHeight(64);
    previewCard->setStyleSheet("QWidget#project-preview-card { background: #323232; border-bottom: 1px solid #252525; }");
    auto* cardLayout = new QHBoxLayout(previewCard);
    cardLayout->setContentsMargins(8, 5, 8, 5);
    cardLayout->setSpacing(9);

    auto* thumb = new MiniPreviewSwatch(previewCard);
    cardLayout->addWidget(thumb);

    auto* metaCol = new QVBoxLayout;
    metaCol->setContentsMargins(0, 2, 0, 0);
    metaCol->setSpacing(2);
    auto* metaName = new QLabel(previewCard);
    metaName->setProperty("role", "heading");
    auto* metaLine1 = new QLabel(previewCard);
    metaLine1->setProperty("role", "muted");
    auto* metaLine2 = new QLabel(previewCard);
    metaLine2->setProperty("role", "muted");
    metaCol->addWidget(metaName);
    metaCol->addWidget(metaLine1);
    metaCol->addWidget(metaLine2);
    metaCol->addStretch(1);
    cardLayout->addLayout(metaCol, 1);
    layout->addWidget(previewCard);

    // Rounded pill AE Search bar on seamless #323232
    auto* searchBar = new QWidget(panel);
    searchBar->setStyleSheet("background: #323232; border-bottom: 1px solid #252525;");
    auto* searchLayout = new QHBoxLayout(searchBar);
    searchLayout->setContentsMargins(7, 4, 7, 4);
    searchLayout->setSpacing(4);
    auto* searchEdit = new QLineEdit(searchBar);
    searchEdit->setObjectName("project-search");
    searchEdit->setProperty("aeSearch", true);
    searchEdit->setAccessibleName("Search project assets");
    searchEdit->setPlaceholderText("Search");
    searchEdit->setClearButtonEnabled(true);
    searchEdit->setFixedHeight(20);
    searchLayout->addWidget(searchEdit);
    layout->addWidget(searchBar);

    // Dense AE Project Asset Tree
    auto* tree = new QTreeWidget(panel);
    tree->setObjectName("project-tree");
    tree->setAccessibleName("Project assets");
    tree->setHeaderLabels({"Name", "Type", "Size", "Duration"});
    tree->setAlternatingRowColors(true);
    tree->setIndentation(12);
    tree->setSortingEnabled(false);
    tree->setUniformRowHeights(true);
    tree->setContextMenuPolicy(Qt::CustomContextMenu);
    tree->header()->setStretchLastSection(true);
    tree->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    tree->header()->setSectionResizeMode(1, QHeaderView::Interactive);
    tree->header()->setSectionResizeMode(2, QHeaderView::Interactive);
    tree->header()->setSectionResizeMode(3, QHeaderView::Interactive);
    tree->setColumnWidth(0, 108);
    tree->setColumnWidth(1, 78);
    tree->setColumnWidth(2, 64);
    tree->setColumnWidth(3, 56);
    layout->addWidget(tree, 1);

    // Bottom AE Project Footer Bar (22px, seamless #323232)
    auto* footer = new QWidget(panel);
    footer->setObjectName("project-footer");
    footer->setFixedHeight(22);
    footer->setStyleSheet("QWidget#project-footer { background: #323232; border-top: 1px solid #252525; }");
    auto* footLayout = new QHBoxLayout(footer);
    footLayout->setContentsMargins(5, 1, 8, 1);
    footLayout->setSpacing(3);

    auto* newCompBtn = new QToolButton(footer);
    newCompBtn->setObjectName("project-new-comp");
    newCompBtn->setProperty("aeFlat", true);
    newCompBtn->setToolTip("Create a new Composition");
    newCompBtn->setIcon(makeIcon(IconId::NewComp, 13, kTextSecondary));
    newCompBtn->setIconSize(QSize(13, 13));
    newCompBtn->setFixedSize(20, 18);

    auto* newSolidBtn = new QToolButton(footer);
    newSolidBtn->setObjectName("project-new-solid");
    newSolidBtn->setProperty("aeFlat", true);
    newSolidBtn->setToolTip("Add Solid Layer to Active Composition");
    newSolidBtn->setIcon(makeIcon(IconId::Solid, 13, kTextSecondary));
    newSolidBtn->setIconSize(QSize(13, 13));
    newSolidBtn->setFixedSize(20, 18);

    auto* bpcLabel = new QLabel("32 bpc", footer);
    bpcLabel->setProperty("role", "muted");
    bpcLabel->setToolTip("Linear 32-bit float HDR GPU pipeline");

    auto* countLabel = new QLabel(footer);
    countLabel->setProperty("role", "muted");

    footLayout->addWidget(newCompBtn);
    footLayout->addWidget(newSolidBtn);
    footLayout->addSpacing(6);
    footLayout->addWidget(bpcLabel);
    footLayout->addStretch(1);
    footLayout->addWidget(countLabel);
    layout->addWidget(footer);

    const auto updatePreviewCard = [&session, thumb, metaName, metaLine1, metaLine2](QTreeWidgetItem* item) {
        const auto& project = session.document().project();
        const EntityId compId = item ? item->data(0, Qt::UserRole).toULongLong() : session.document().active_comp_id();
        for (const auto& comp : project.comps) {
            if (comp.id == compId) {
                thumb->setCompInfo(comp.width, comp.height, true);
                metaName->setText(QString::fromStdString(comp.name));
                metaLine1->setText(QString("%1 \u00d7 %2 (1.00)")
                                       .arg(comp.width)
                                       .arg(comp.height));
                metaLine2->setText(QString("%1, %2 fps")
                                       .arg(formatDuration(comp.duration, comp.frame_rate))
                                       .arg(comp.frame_rate.value(), 0, 'f', 2));
                return;
            }
        }
        if (item) {
            thumb->setCompInfo(1920, 1080, false);
            metaName->setText(item->text(0));
            metaLine1->setText(item->text(1));
            metaLine2->setText(item->text(2));
        }
    };

    const auto refresh = [&session, tree, countLabel, searchEdit, updatePreviewCard] {
        tree->clear();
        const auto& project = session.document().project();
        const QIcon compIcon = makeIcon(IconId::Comp, 13, kAccentBlue);
        const QIcon folderIcon = makeIcon(IconId::Folder, 13, kTextSecondary);
        const QIcon solidIcon = makeIcon(IconId::Solid, 13, QColor("#c45b50"));
        const QIcon footageIcon = makeIcon(IconId::Footage, 13, QColor("#7ea9b8"));

        QTreeWidgetItem* precomps = nullptr;
        QTreeWidgetItem* activeItem = nullptr;

        for (const auto& comp : project.comps) {
            const bool isPrimary = (comp.id == project.comps.front().id);
            if (!isPrimary && !precomps) {
                precomps = new QTreeWidgetItem(tree, {"Precomps", "Folder", "", ""});
                precomps->setIcon(0, folderIcon);
            }
            const QStringList cols{
                QString::fromStdString(comp.name),
                "Composition",
                QString("%1\u00d7%2").arg(comp.width).arg(comp.height),
                formatDuration(comp.duration, comp.frame_rate)};
            auto* item = isPrimary ? new QTreeWidgetItem(tree, cols)
                                   : new QTreeWidgetItem(precomps, cols);
            item->setIcon(0, compIcon);
            item->setData(0, Qt::UserRole, QVariant::fromValue<qulonglong>(comp.id));
            if (comp.id == session.document().active_comp_id()) {
                tree->setCurrentItem(item);
                activeItem = item;
            }
        }

        if (!project.assets.empty()) {
            auto* artwork = new QTreeWidgetItem(tree, {"Artwork", "Folder", "", ""});
            artwork->setIcon(0, folderIcon);
            for (const auto& asset : project.assets) {
                const QString type = asset.kind == AssetKind::Solid ? "Solid"
                    : asset.kind == AssetKind::Audio ? "Audio" : "Footage";
                const QString sz = (asset.width > 0 && asset.height > 0)
                    ? QString("%1\u00d7%2").arg(asset.width).arg(asset.height)
                    : QString();
                auto* item = new QTreeWidgetItem(artwork, {QString::fromStdString(asset.name), type, sz, ""});
                item->setIcon(0, asset.kind == AssetKind::Solid ? solidIcon : footageIcon);
            }
        }

        tree->expandAll();
        countLabel->setText(QString("%1 comps, %2 items").arg(project.comps.size()).arg(project.assets.size()));
        updatePreviewCard(activeItem);

        // Re-apply search filter if present
        const QString query = searchEdit->text().trimmed();
        if (!query.isEmpty()) {
            for (int i = 0; i < tree->topLevelItemCount(); ++i) {
                auto* top = tree->topLevelItem(i);
                if (top->childCount() == 0) {
                    top->setHidden(!top->text(0).contains(query, Qt::CaseInsensitive));
                } else {
                    bool anyChild = false;
                    for (int j = 0; j < top->childCount(); ++j) {
                        const bool m = top->child(j)->text(0).contains(query, Qt::CaseInsensitive);
                        top->child(j)->setHidden(!m);
                        anyChild |= m;
                    }
                    top->setHidden(!anyChild && !top->text(0).contains(query, Qt::CaseInsensitive));
                }
            }
        }
    };

    QObject::connect(tree, &QTreeWidget::currentItemChanged, panel, [updatePreviewCard](QTreeWidgetItem* cur, QTreeWidgetItem*) {
        updatePreviewCard(cur);
    });
    QObject::connect(tree, &QTreeWidget::itemDoubleClicked, panel, [&session](QTreeWidgetItem* item) {
        const auto id = item->data(0, Qt::UserRole).toULongLong();
        if (id != 0)
            session.openComposition(id);
    });
    QObject::connect(tree, &QTreeWidget::customContextMenuRequested, panel, [&session, tree](const QPoint& pt) {
        auto* item = tree->itemAt(pt);
        QMenu menu(tree);
        if (item && item->data(0, Qt::UserRole).toULongLong() != 0) {
            const auto id = item->data(0, Qt::UserRole).toULongLong();
            QObject::connect(menu.addAction("Open Composition"), &QAction::triggered, &session,
                             [&session, id] { session.openComposition(id); });
            menu.addSeparator();
        }
        QObject::connect(menu.addAction("New Composition..."), &QAction::triggered, &session,
                         &StudioSession::createNewComposition);
        QObject::connect(menu.addAction("Add Solid Layer"), &QAction::triggered, &session,
                         [&session] { session.addLayer(LayerKind::Solid); });
        menu.exec(tree->viewport()->mapToGlobal(pt));
    });
    QObject::connect(searchEdit, &QLineEdit::textChanged, panel, [refresh] { refresh(); });
    QObject::connect(newCompBtn, &QToolButton::clicked, &session, &StudioSession::createNewComposition);
    QObject::connect(newSolidBtn, &QToolButton::clicked, &session, [&session] { session.addLayer(LayerKind::Solid); });
    QObject::connect(&session, &StudioSession::sceneChanged, panel, refresh);

    refresh();
    return panel;
}
