#pragma once

#include "PriceCheck.h"

#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>
#include <string>

// Reads the game's log while the app is open (owner, 2026-12-06) for price checks: every second, what the game added
// since the last look. It starts at the log's end, so only checks made while the app runs count; a log the game
// rewrote (it does at each start) is read from its top. Nothing but the price checks is kept.
class GameLogWatcher : public QObject {
    Q_OBJECT

public:
    // `path` gives the log's path now ("" while no game folder is set), asked at each look.
    explicit GameLogWatcher(std::function<QString()> path, bool watching = true, QObject* parent = nullptr);
    // Off, the log is not read at all; on again, it starts at the log's end as when the app opens.
    void setWatching(bool on);
    void poll();   // one look now (the timer's; the window check calls it too)

signals:
    void priceChecked(const gamelog::PriceCheck& check);

private:
    std::function<QString()> path_;
    bool watching_ = true;
    QString file_;          // the log being read
    qint64 offset_ = -1;    // bytes read so far (-1: not opened yet)
    std::string pending_;   // read but not yet complete (a line, or a search still being written)
    QTimer timer_;
};
