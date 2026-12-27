/*******************************************************************************
 * gui/PulseCharts.cpp                                                         *
 *                                                                             *
 * Copyright (C) 2026 RetroShare Team <retroshare.project@gmail.com>           *
 *                                                                             *
 * This program is free software: you can redistribute it and/or modify        *
 * it under the terms of the GNU Affero General Public License as              *
 * published by the Free Software Foundation, either version 3 of the          *
 * License, or (at your option) any later version.                             *
 *                                                                             *
 * This program is distributed in the hope that it will be useful,             *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of              *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the                *
 * GNU Affero General Public License for more details.                         *
 *                                                                             *
 * You should have received a copy of the GNU Affero General Public License    *
 * along with this program. If not, see <https://www.gnu.org/licenses/>.       *
 *                                                                             *
 *******************************************************************************/


#include "PulseCharts.h"

#include <QHelpEvent>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

namespace {
const int SLOT_WIDTH = 34; // one author
const int AVATAR_SIZE = 18;

QColor faded(const QPalette &palette, qreal t)
{
    const QColor a = palette.color(QPalette::WindowText), b = palette.color(QPalette::Window);
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}
}

QPixmap authorPixmap(const QString &name, int size, qreal ratio)
{
    QPixmap pixmap(int(size * ratio), int(size * ratio));
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor::fromHsv(int(qHash(name) % 360), 130, 170));
    p.drawEllipse(QRectF(0, 0, size, size));
    QFont font;
    font.setBold(true);
    font.setPixelSize(size / 2);
    p.setFont(font);
    p.setPen(Qt::white);
    p.drawText(QRectF(0, 0, size, size), Qt::AlignCenter, name.isEmpty() ? QString("?") : name.left(1).toUpper());
    return pixmap;
}

void PulseBar::setParts(const QVector<QPair<int, QColor>> &parts)
{
    mParts = parts;
    update();
}

void PulseBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath shape;
    shape.addRoundedRect(QRectF(rect()), 3, 3);
    p.setClipPath(shape);
    int total = 0;
    for (const auto &part : mParts) total += part.first;
    if (total == 0) {
        p.fillRect(rect(), faded(palette(), 0.82));
        return;
    }
    int before = 0;
    for (const auto &part : mParts) {
        if (part.first <= 0) continue;
        const qreal left = before > 0 ? qreal(width()) * before / total + 1 : 0; // small gap
        before += part.first;
        p.fillRect(QRectF(left, 0, qreal(width()) * before / total - left, height()), part.second);
    }
}

CommittersChart::CommittersChart(QWidget *parent)
    : QWidget(parent)
{
}

void CommittersChart::setAuthors(const std::vector<GitActivity::Author> &authors)
{
    mAuthors = authors;
    update();
}

int CommittersChart::leftMargin() const
{
    const qulonglong most = mAuthors.empty() ? 0 : mAuthors.front().commits;
    return fontMetrics().horizontalAdvance(QLocale().toString(most)) + fontMetrics().height() / 2;
}

int CommittersChart::visibleAuthors() const
{
    return qMin(int(mAuthors.size()), qMax(0, (width() - leftMargin()) / SLOT_WIDTH));
}

void CommittersChart::paintEvent(QPaintEvent *)
{
    if (mAuthors.empty()) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const int fh = fontMetrics().height();
    const int left = leftMargin();
    const qreal top = fh / 2.0 + 1, bottom = height() - AVATAR_SIZE - 8;
    if (bottom - top < 10) return;
    const qulonglong most = mAuthors.front().commits; // sorted

    // Zero, half and the maximum are enough for this small chart.
    QVector<qulonglong> marks{0, most};
    if (most % 2 == 0 && bottom - top > fh * 3) marks << most / 2;
    for (const qulonglong mark : marks) {
        const qreal y = int(bottom - (bottom - top) * mark / most) + 0.5;
        p.setPen(mark == 0 ? QPen(faded(palette(), 0.35), 1) : QPen(faded(palette(), 0.82), 1, Qt::DashLine));
        p.drawLine(QPointF(left, y), QPointF(width(), y));
        p.setPen(faded(palette(), 0.35));
        p.drawText(QRectF(0, y - fh / 2.0, left - fh / 3.0, fh), Qt::AlignRight | Qt::AlignVCenter, QLocale().toString(mark));
    }
    for (int i = 0; i < visibleAuthors(); ++i) {
        const GitActivity::Author &author = mAuthors[size_t(i)];
        const int center = left + i * SLOT_WIDTH + SLOT_WIDTH / 2;
        const qreal h = qMax<qreal>(1, (bottom - top) * author.commits / most);
        p.fillRect(QRectF(center - 9, bottom - h, 18, h), QColor(48, 161, 78));
        p.drawPixmap(center - AVATAR_SIZE / 2, height() - AVATAR_SIZE - 2,
                     authorPixmap(QString::fromStdString(author.name), AVATAR_SIZE, devicePixelRatioF()));
    }
}

bool CommittersChart::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        const QHelpEvent *help = static_cast<QHelpEvent *>(event);
        const int x = help->pos().x() - leftMargin();
        const int index = x < 0 ? -1 : x / SLOT_WIDTH;
        if (index >= 0 && index < visibleAuthors()) {
            const GitActivity::Author &author = mAuthors[size_t(index)];
            QToolTip::showText(help->globalPos(), QString("<b>%1</b><br/>%2")
                .arg(QString::fromStdString(author.name).toHtmlEscaped(),
                     author.commits == 1 ? tr("1 commit") : tr("%1 commits").arg(QLocale().toString(qulonglong(author.commits)))), this);
        } else {
            QToolTip::hideText();
        }
        return true;
    }
    return QWidget::event(event);
}
