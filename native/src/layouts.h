#pragma once
#include <QtWidgets>
#include <algorithm>
namespace hexagon {
class FeedbackButton : public QPushButton {
  public:
    using QPushButton::QPushButton;

  protected:
    void enterEvent(QEnterEvent *event) override {
        QPushButton::enterEvent(event);
        pointerOver = true;
        update();
    }
    void leaveEvent(QEvent *event) override {
        QPushButton::leaveEvent(event);
        pointerOver = false;
        update();
    }
    void initStyleOption(QStyleOptionButton *option) const override {
        QPushButton::initStyleOption(option);
        option->state.setFlag(QStyle::State_MouseOver, pointerOver);
    }

  private:
    bool pointerOver = false;
};

// Action rows wrap only on a resize or font change; controls retain identity.
class ActionLayout : public QHBoxLayout {
  public:
    using QHBoxLayout::QHBoxLayout;
    bool hasHeightForWidth() const override {
        return true;
    }
    int heightForWidth(int width) const override {
        return arrange(QRect(0, 0, width, 0), false);
    }
    int minimumHeightForWidth(int width) const override {
        return heightForWidth(width);
    }
    QSize minimumSize() const override {
        QSize result;
        for (int i = 0; i < count(); ++i)
            if (itemAt(i)->widget())
                result = result.expandedTo(itemAt(i)->minimumSize());
        return result;
    }
    QSize sizeHint() const override {
        return QSize(600, heightForWidth(600));
    }
    void setGeometry(const QRect &rect) override {
        QLayout::setGeometry(rect);
        arrange(rect, true);
    }

  private:
    int arrange(QRect rect, bool apply) const {
        int y = rect.y(), x = rect.x(), height = 0;
        const int gap = spacing() < 0 ? 8 : spacing();
        QList<int> row;
        QList<int> widths;
        int used = 0;
        auto finish = [&] {
            int weight = 0;
            for (int i : row)
                weight += stretch(i);
            int extra = qMax(0, rect.width() - used);
            int left = rect.x();
            for (int k = 0; k < row.size(); ++k) {
                int i = row[k];
                int width = widths[k] + (weight ? extra * stretch(i) / weight : 0);
                if (apply)
                    itemAt(i)->setGeometry(QRect(left, y, width, height));
                left += width + gap;
            }
            y += height + gap;
            row.clear();
            widths.clear();
            used = 0;
            height = 0;
            x = rect.x();
        };
        for (int i = 0; i < count(); ++i) {
            auto item = itemAt(i);
            if (!item->widget() || item->isEmpty())
                continue;
            int width =
                qMin(rect.width(), qMax(item->minimumSize().width(),
                                        qMin(item->sizeHint().width(), stretch(i) > 0 ? 320 : rect.width())));
            if (!row.empty() && used + gap + width > rect.width())
                finish();
            if (!row.empty())
                used += gap;
            row << i;
            widths << width;
            used += width;
            height = qMax(height, item->sizeHint().height());
        }
        if (!row.empty())
            finish();
        Q_UNUSED(x);
        return qMax(0, y - rect.y() - gap);
    }
};
class PagedTree : public QTreeWidget {
  public:
    explicit PagedTree(QWidget *parent = nullptr) : QTreeWidget(parent) {
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    }
    QLabel *counter = nullptr;
    QPushButton *previous = nullptr, *next = nullptr;
    int page = 0, perPage = 1;
    void paginate() {
        if (!counter)
            return;
        int rowHeight = fontMetrics().height() + 16;
        if (topLevelItemCount())
            rowHeight = qMax(rowHeight, sizeHintForRow(0));
        perPage = qMax(1, viewport()->height() / qMax(1, rowHeight));
        int total = qMax(1, (topLevelItemCount() + perPage - 1) / perPage);
        page = qBound(0, page, total - 1);
        for (int i = 0; i < topLevelItemCount(); ++i) {
            auto item = topLevelItem(i);
            const bool hidden = i / perPage != page;
            if (item->isHidden() != hidden)
                item->setHidden(hidden);
        }
        if (currentItem() && currentItem()->isHidden() && topLevelItemCount())
            setCurrentItem(topLevelItem(page * perPage));
        const auto caption = QString("第 %1 / %2 页 · %3 条").arg(page + 1).arg(total).arg(topLevelItemCount());
        if (counter->text() != caption)
            counter->setText(caption);
        previous->setEnabled(page > 0);
        next->setEnabled(page + 1 < total);
    }

  protected:
    void resizeEvent(QResizeEvent *event) override {
        QTreeWidget::resizeEvent(event);
        QTimer::singleShot(0, this, [this] { paginate(); });
    }
};
inline QVBoxLayout *tabPage(QTabWidget *tabs, const QString &name) {
    auto widget = new QWidget;
    auto layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 12, 0, 0);
    layout->setSpacing(12);
    tabs->addTab(widget, name);
    return layout;
}

class AdaptivePanels : public QWidget {
  public:
    AdaptivePanels(int wideMin, int columns, int wideHeight = 0)
        : wideMin(wideMin), columns(columns), wideHeight(wideHeight) {
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        tabs = new QTabBar;
        tabs->setExpanding(false);
        layout->addWidget(tabs);
        auto body = new QWidget;
        grid = new QGridLayout(body);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(12);
        layout->addWidget(body, 1);
        connect(tabs, &QTabBar::currentChanged, this, [this] { arrange(); });
    }
    QVBoxLayout *addPanel(const QString &title) {
        auto widget = new QWidget(grid->parentWidget());
        auto layout = new QVBoxLayout(widget);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(10);
        panels.append(widget);
        tabs->addTab(title);
        arrange();
        return layout;
    }
    void showPanel(int index) {
        tabs->setCurrentIndex(index);
        arrange();
    }
    void setRowStretch(int row, int stretch) {
        rowWeights[row] = stretch;
        arrange();
    }
    void setColumnStretch(int column, int stretch) {
        weights[column] = stretch;
        arrange();
    }
    void arrange() {
        if (arranging)
            return;
        const QScopedValueRollback guard(arranging, true);
        const int fontExtra = qMax(0, fontMetrics().height() - 24);
        const bool wide =
            width() >= wideMin + fontExtra * 9 && (!wideHeight || height() >= wideHeight + fontExtra * 8);
        tabs->setVisible(!wide);
        for (int i = 0; i < columns; ++i)
            grid->setColumnStretch(i, wide ? weights.value(i, 1) : (i == 0 ? 1 : 0));
        for (auto it = rowWeights.cbegin(); it != rowWeights.cend(); ++it)
            grid->setRowStretch(it.key(), wide ? it.value() : 0);
        for (int i = 0; i < panels.size(); ++i) {
            auto widget = panels.at(i);
            const int position = grid->indexOf(widget);
            const bool visible = wide || i == tabs->currentIndex();
            const int row = wide ? i / columns : 0;
            const int col = wide ? i % columns : 0;
            if (position >= 0) {
                int currentRow, currentCol, rowSpan, colSpan;
                grid->getItemPosition(position, &currentRow, &currentCol, &rowSpan, &colSpan);
                if (visible && currentRow == row && currentCol == col)
                    continue;
                delete grid->takeAt(position);
            }
            if (visible) {
                grid->addWidget(widget, row, col);
                widget->show();
            } else {
                widget->hide();
            }
        }
    }

  protected:
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        arrange();
    }

  private:
    int wideMin, columns, wideHeight;
    QTabBar *tabs;
    QGridLayout *grid;
    QList<QWidget *> panels;
    QHash<int, int> weights, rowWeights;
    bool arranging = false;
};

class CardPager : public QWidget {
  public:
    explicit CardPager(int preferredCardWidth = 0, int maximumColumns = 1)
        : preferredCardWidth(preferredCardWidth), maximumColumns(maximumColumns) {
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(8);
        body = new QWidget;
        layout->addWidget(body, 1);
        auto bodyLayout = new QVBoxLayout(body);
        bodyLayout->setContentsMargins(0, 0, 0, 0);
        bodyLayout->setSpacing(0);
        grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(8);
        bodyLayout->addLayout(grid);
        bodyLayout->addStretch(1);
        empty = new QLabel;
        empty->setWordWrap(true);
        grid->addWidget(empty, 0, 0);
        footer = new QWidget;
        auto actions = new QHBoxLayout(footer);
        actions->setContentsMargins(0, 0, 0, 0);
        previous = new FeedbackButton("上一页");
        next = new FeedbackButton("下一页");
        previous->setCursor(Qt::PointingHandCursor);
        next->setCursor(Qt::PointingHandCursor);
        counter = new QLabel;
        actions->addWidget(previous);
        actions->addWidget(counter, 1, Qt::AlignCenter);
        actions->addWidget(next);
        layout->addWidget(footer);
        connect(previous, &QPushButton::clicked, this, [this] {
            --page;
            showPage();
        });
        connect(next, &QPushButton::clicked, this, [this] {
            ++page;
            showPage();
        });
    }
    QSize minimumSizeHint() const override {
        return QSize(0, 0);
    }
    void setCardActionsEnabled(bool enabled) {
        body->setEnabled(enabled);
    }
    void setEmptyMessage(const QString &message) {
        if (empty->text() != message)
            empty->setText(message);
    }
    void setCards(QList<QWidget *> items, const QString &emptyMessage) {
        clearVisibleCards();
        for (auto widget : allCards)
            widget->deleteLater();
        allCards = std::move(items);
        for (auto widget : allCards) {
            widget->setParent(body);
            widget->hide();
        }
        setEmptyMessage(emptyMessage);
        previous->setEnabled(false);
        next->setEnabled(false);
        measuredWidth = -1;
        applyFilter();
    }
    void setFilterText(const QString &text) {
        if (filterText == text)
            return;
        filterText = text;
        pageAnchor = 0;
        applyFilter();
    }
    void invalidateCardSize(QWidget *widget) {
        heights.remove(widget);
        rowsDirty = true;
        scheduleArrange();
    }
    void invalidateCardSizes() {
        measuredWidth = -1;
        scheduleArrange();
    }

  private:
    void applyFilter() {
        cards = allCards;
        if (!filterText.isEmpty())
            cards.removeIf([this](QWidget *card) {
                return !card->property("searchText").toString().contains(filterText, Qt::CaseInsensitive);
            });
        rowsDirty = true;
        visibleFirst = -1;
        if (isVisible())
            arrange();
        else
            scheduleArrange();
    }

  protected:
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        scheduleArrange();
    }
    void showEvent(QShowEvent *event) override {
        QWidget::showEvent(event);
        scheduleArrange();
    }
    void changeEvent(QEvent *event) override {
        QWidget::changeEvent(event);
        if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
            invalidateCardSizes();
    }

  private:
    void scheduleArrange() {
        if (arrangePending)
            return;
        arrangePending = true;
        QTimer::singleShot(0, this, [this] {
            arrangePending = false;
            if (isVisible())
                arrange();
        });
    }

    void arrange() {
        const int width = contentsRect().width();
        if (width != measuredWidth) {
            measuredWidth = width;
            heights.clear();
            rowsDirty = true;
        }
        if (rowsDirty) {
            rowsDirty = false;
            columns = preferredCardWidth ? qBound(1, width / preferredCardWidth, maximumColumns) : 1;
            const int gap = grid->horizontalSpacing();
            const int cardWidth = qMax(1, (width - (columns - 1) * gap) / columns);
            rowHeights.clear();
            for (int i = 0; i < cards.size(); ++i) {
                auto widget = cards.at(i);
                int cardHeight = heights.value(widget, -1);
                if (cardHeight < 0) {
                    widget->ensurePolished();
                    cardHeight = widget->heightForWidth(cardWidth);
                    if (cardHeight < 0)
                        cardHeight = widget->sizeHint().height();
                    cardHeight = qBound(widget->minimumHeight(), cardHeight, widget->maximumHeight());
                    heights.insert(widget, cardHeight);
                }
                if (i % columns == 0)
                    rowHeights.append(cardHeight);
                else
                    rowHeights.last() = qMax(rowHeights.last(), cardHeight);
            }
        }

        const int gap = grid->verticalSpacing();
        int totalHeight = qMax(0, int(rowHeights.size()) - 1) * gap;
        for (int rowHeight : rowHeights)
            totalHeight += rowHeight;
        const int available = contentsRect().height();
        const int pageHeight = available - footer->sizeHint().height() - layout()->spacing();
        pageStarts = {0};
        if (totalHeight > available) {
            int used = 0;
            for (int row = 0; row < rowHeights.size(); ++row) {
                const int rowHeight = rowHeights.at(row);
                if (used > 0 && used + gap + rowHeight > pageHeight) {
                    pageStarts.append(row * columns);
                    used = 0;
                }
                used += (used ? gap : 0) + rowHeight;
            }
        }
        pageStarts.append(int(cards.size()));
        page = int(std::upper_bound(pageStarts.cbegin(), pageStarts.cend() - 1, pageAnchor) -
                   pageStarts.cbegin()) - 1;
        showPage();
    }

    void clearVisibleCards() {
        for (int i = grid->count() - 1; i >= 0; --i) {
            auto widget = grid->itemAt(i)->widget();
            if (widget != empty) {
                delete grid->takeAt(i);
                widget->hide();
            }
        }
        visibleFirst = -1;
    }

    void showPage() {
        const int pages = int(pageStarts.size()) - 1;
        page = qBound(0, page, pages - 1);
        const int first = pageStarts.at(page);
        const int count = pageStarts.at(page + 1) - first;
        pageAnchor = first;
        if (first != visibleFirst || count != visibleCount || columns != visibleColumns) {
            clearVisibleCards();
            for (int column = 0; column < maximumColumns; ++column)
                grid->setColumnStretch(column, column < columns ? 1 : 0);
            for (int offset = 0; offset < count; ++offset) {
                auto widget = cards.at(first + offset);
                grid->addWidget(widget, offset / columns, offset % columns);
                widget->show();
            }
            visibleFirst = first;
            visibleCount = count;
            visibleColumns = columns;
        }
        empty->setVisible(cards.isEmpty());
        footer->setVisible(pages > 1);
        previous->setEnabled(page > 0);
        next->setEnabled(page + 1 < pages);
        const auto caption = QString("%1 / %2 页 · %3 项").arg(page + 1).arg(pages).arg(cards.size());
        if (counter->text() != caption)
            counter->setText(caption);
    }

    int preferredCardWidth, maximumColumns, page = 0, pageAnchor = 0, columns = 1, measuredWidth = -1;
    int visibleFirst = -1, visibleCount = 0, visibleColumns = 0;
    bool arrangePending = false, rowsDirty = true;
    QString filterText;
    QHash<QWidget *, int> heights;
    QList<int> rowHeights, pageStarts{0, 0};
    QWidget *body, *footer;
    QGridLayout *grid;
    QLabel *empty, *counter;
    QPushButton *previous, *next;
    QList<QWidget *> allCards, cards;
};

} // namespace hexagon
