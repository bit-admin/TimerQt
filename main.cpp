#include <QApplication>
#include <QWidget>
#include <QTimer>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QPropertyAnimation>
#include <QMenu>
#include <QAction>
#include <QFontDatabase>

enum class Mode { Stopwatch, Timer };

class TimerWindow : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal hoverStrength READ hoverStrength WRITE setHoverStrength)
    Q_PROPERTY(qreal pressScale READ pressScale WRITE setPressScale)
    Q_PROPERTY(qreal blinkStrength READ blinkStrength WRITE setBlinkStrength)

public:
    TimerWindow(QWidget *parent = nullptr)
        : QWidget(parent),
          uiTimer(new QTimer(this)),
          hoverAnim(new QPropertyAnimation(this, "hoverStrength", this)),
          pressAnim(new QPropertyAnimation(this, "pressScale", this)),
          blinkAnim(new QPropertyAnimation(this, "blinkStrength", this)) {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_Hover);
        setMouseTracking(true);

        resize(280, 100);

        uiTimer->setInterval(50);
        connect(uiTimer, &QTimer::timeout, this, [this]() {
            checkTimerFinished();
            update();
        });

        hoverAnim->setDuration(140);
        hoverAnim->setEasingCurve(QEasingCurve::OutCubic);

        pressAnim->setDuration(90);
        pressAnim->setEasingCurve(QEasingCurve::OutCubic);

        blinkAnim->setDuration(500);
        blinkAnim->setLoopCount(-1);
        blinkAnim->setStartValue(0.0);
        blinkAnim->setEndValue(1.0);

        m_hoverStrength = 0.0;
        m_pressScale = 1.0;
        m_blinkStrength = 0.0;
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF r = rect().adjusted(12, 12, -12, -12);
        const QPointF c = r.center();
        const qreal s = m_pressScale;

        QTransform t;
        t.translate(c.x(), c.y());
        t.scale(s, s);
        t.translate(-c.x(), -c.y());
        p.setTransform(t);

        const int baseAlpha = 200;
        const int hoverBoost = 22;
        const int a = baseAlpha + int(hoverBoost * m_hoverStrength);

        const qreal shadowStrength = 0.30 + 0.25 * m_hoverStrength;
        QColor shadow(0, 0, 0, int(140 * shadowStrength));
        for (int i = 0; i < 10; ++i) {
            const qreal grow = i * 0.9;
            QRectF sr = r.adjusted(-grow, -grow + 1.0, grow, grow + 1.5);
            QColor sCol = shadow;
            sCol.setAlphaF(shadow.alphaF() * (1.0 - i / 10.0));
            p.setBrush(sCol);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(sr, 18, 18);
        }

        p.setBrush(QColor(30, 30, 30, a));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(r, 18, 18);

        QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        font.setPointSize(46);
        font.setWeight(QFont::DemiBold);
        p.setFont(font);

        int textAlpha = 240;
        if (m_timerFinished && m_mode == Mode::Timer) {
            textAlpha = 80 + int(160 * m_blinkStrength);
        }
        p.setPen(QColor(255, 255, 255, textAlpha));

        p.drawText(r, Qt::AlignCenter, currentDisplayTime());
    }

    void enterEvent(QEnterEvent *) override {
        animateHoverTo(1.0);
        setCursor(Qt::OpenHandCursor);
    }

    void leaveEvent(QEvent *) override {
        animateHoverTo(0.0);
        if (!m_dragging && !m_pressed) {
            unsetCursor();
        }
    }

    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton) {
            m_pressed = true;
            m_dragging = false;
            m_pressPos = e->pos();
            m_dragPos = e->globalPosition().toPoint() - frameGeometry().topLeft();

            setCursor(Qt::ClosedHandCursor);
            animatePressTo(0.985);
            e->accept();
            return;
        }
        QWidget::mousePressEvent(e);
    }

    void mouseMoveEvent(QMouseEvent *e) override {
        if (m_pressed && (e->buttons() & Qt::LeftButton)) {
            const int dist = (e->pos() - m_pressPos).manhattanLength();
            if (dist >= QApplication::startDragDistance()) {
                m_dragging = true;
            }
            move(e->globalPosition().toPoint() - m_dragPos);
            e->accept();
            return;
        }
        QWidget::mouseMoveEvent(e);
    }

    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton && m_pressed) {
            m_pressed = false;

            if (rect().contains(e->pos())) {
                setCursor(Qt::OpenHandCursor);
            } else {
                unsetCursor();
            }

            animatePressTo(1.0);

            if (!m_dragging) {
                toggleRunning();
            }

            e->accept();
            return;
        }
        QWidget::mouseReleaseEvent(e);
    }

    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton) {
            reset();
            e->accept();
            return;
        }
        QWidget::mouseDoubleClickEvent(e);
    }

    void contextMenuEvent(QContextMenuEvent *e) override {
        QMenu menu(this);

        QAction *toggleAct = menu.addAction(m_running ? "Pause" : "Start");
        QAction *resetAct = menu.addAction("Reset");
        menu.addSeparator();

        QMenu *modeMenu = menu.addMenu("Mode");
        QAction *stopwatchAct = modeMenu->addAction("Stopwatch");
        QAction *timerAct = modeMenu->addAction("Timer");
        stopwatchAct->setCheckable(true);
        timerAct->setCheckable(true);
        stopwatchAct->setChecked(m_mode == Mode::Stopwatch);
        timerAct->setChecked(m_mode == Mode::Timer);

        menu.addSeparator();

        QAction *aotAct = menu.addAction("Always on Top");
        aotAct->setCheckable(true);
        aotAct->setChecked(windowFlags() & Qt::WindowStaysOnTopHint);

        menu.addSeparator();
        QAction *quitAct = menu.addAction("Quit");

        QAction *chosen = menu.exec(e->globalPos());
        if (!chosen) return;

        if (chosen == toggleAct) toggleRunning();
        else if (chosen == resetAct) reset();
        else if (chosen == stopwatchAct) setMode(Mode::Stopwatch);
        else if (chosen == timerAct) setMode(Mode::Timer);
        else if (chosen == aotAct) setAlwaysOnTop(aotAct->isChecked());
        else if (chosen == quitAct) close();
    }

    void keyPressEvent(QKeyEvent *e) override {
        switch (e->key()) {
        case Qt::Key_Escape:
            close();
            return;
        case Qt::Key_Space:
            toggleRunning();
            return;
        case Qt::Key_R:
            reset();
            return;
        default:
            break;
        }
        QWidget::keyPressEvent(e);
    }

    void wheelEvent(QWheelEvent *e) override {
        if (m_mode != Mode::Timer || m_running) {
            e->ignore();
            return;
        }

        m_wheelAccumulator += e->angleDelta().y();
        const int threshold = 240;

        if (qAbs(m_wheelAccumulator) < threshold) {
            e->accept();
            return;
        }

        int delta = m_wheelAccumulator > 0 ? 1 : -1;
        m_wheelAccumulator = 0;

        const QRectF r = rect().adjusted(12, 12, -12, -12);
        int zone = getDigitZone(e->position(), r);

        switch (zone) {
        case 0:
            m_timerHours = qBound(0, m_timerHours + delta, 99);
            break;
        case 1:
            m_timerMinutes = qBound(0, m_timerMinutes + delta, 59);
            break;
        case 2:
            m_timerSeconds = qBound(0, m_timerSeconds + delta, 59);
            break;
        }

        update();
        e->accept();
    }

private:
    qint64 currentElapsedMs() const {
        return m_accumulatedMs + (m_running ? m_runTimer.elapsed() : 0);
    }

    static QString formattedTimeMs(qint64 ms) {
        const int totalSeconds = int(ms / 1000);
        const int hours = totalSeconds / 3600;
        const int minutes = (totalSeconds % 3600) / 60;
        const int seconds = totalSeconds % 60;

        return QString("%1:%2:%3")
            .arg(hours, 2, 10, QChar('0'))
            .arg(minutes, 2, 10, QChar('0'))
            .arg(seconds, 2, 10, QChar('0'));
    }

    QString currentDisplayTime() {
        if (m_mode == Mode::Stopwatch) {
            return formattedTimeMs(currentElapsedMs());
        } else {
            if (m_timerFinished) {
                return QString("00:00:00");
            }
            if (!m_running && m_accumulatedMs == 0) {
                return QString("%1:%2:%3")
                    .arg(m_timerHours, 2, 10, QChar('0'))
                    .arg(m_timerMinutes, 2, 10, QChar('0'))
                    .arg(m_timerSeconds, 2, 10, QChar('0'));
            }
            qint64 remaining = timerDurationMs() - currentElapsedMs();
            if (remaining <= 0) {
                return QString("00:00:00");
            }
            return formattedTimeMs(remaining);
        }
    }

    void toggleRunning() {
        if (m_timerFinished) {
            reset();
            return;
        }

        if (m_running) {
            m_accumulatedMs += m_runTimer.elapsed();
            m_running = false;
            uiTimer->stop();
        } else {
            m_runTimer.restart();
            m_running = true;
            uiTimer->start();
        }
        update();
    }

    void checkTimerFinished() {
        if (m_mode == Mode::Timer && m_running) {
            qint64 remaining = timerDurationMs() - currentElapsedMs();
            if (remaining <= 0) {
                m_running = false;
                m_timerFinished = true;
                uiTimer->stop();
                startBlinking();
                update();
            }
        }
    }

    void reset() {
        m_running = false;
        uiTimer->stop();
        m_accumulatedMs = 0;
        m_timerFinished = false;
        stopBlinking();
        update();
    }

    void setAlwaysOnTop(bool on) {
        Qt::WindowFlags f = windowFlags();
        if (on) f |= Qt::WindowStaysOnTopHint;
        else f &= ~Qt::WindowStaysOnTopHint;

        setWindowFlags(f);
        show();
    }

    void setMode(Mode mode) {
        if (m_mode == mode) return;
        m_mode = mode;
        reset();
        update();
    }

    qreal hoverStrength() const { return m_hoverStrength; }
    void setHoverStrength(qreal v) { m_hoverStrength = qBound(0.0, v, 1.0); update(); }

    qreal pressScale() const { return m_pressScale; }
    void setPressScale(qreal v) { m_pressScale = qBound(0.96, v, 1.0); update(); }

    void animateHoverTo(qreal target) {
        hoverAnim->stop();
        hoverAnim->setStartValue(m_hoverStrength);
        hoverAnim->setEndValue(target);
        hoverAnim->start();
    }

    void animatePressTo(qreal target) {
        pressAnim->stop();
        pressAnim->setStartValue(m_pressScale);
        pressAnim->setEndValue(target);
        pressAnim->start();
    }

    qreal blinkStrength() const { return m_blinkStrength; }
    void setBlinkStrength(qreal v) { m_blinkStrength = qBound(0.0, v, 1.0); update(); }

    void startBlinking() {
        if (blinkAnim->state() != QAbstractAnimation::Running) {
            blinkAnim->start();
        }
    }

    void stopBlinking() {
        blinkAnim->stop();
        m_blinkStrength = 0.0;
        update();
    }

    qint64 timerDurationMs() const {
        return (m_timerHours * 3600 + m_timerMinutes * 60 + m_timerSeconds) * 1000LL;
    }

    int getDigitZone(const QPointF &pos, const QRectF &textRect) const {
        qreal zoneWidth = textRect.width() / 3.0;
        qreal relX = pos.x() - textRect.left();
        if (relX < zoneWidth) return 0;
        if (relX < zoneWidth * 2) return 1;
        return 2;
    }

private:
    QTimer *uiTimer;
    QElapsedTimer m_runTimer;

    Mode m_mode = Mode::Stopwatch;
    int m_timerHours = 1;
    int m_timerMinutes = 0;
    int m_timerSeconds = 0;
    bool m_timerFinished = false;
    int m_wheelAccumulator = 0;

    qint64 m_accumulatedMs = 0;
    bool m_running = false;

    bool m_pressed = false;
    bool m_dragging = false;
    QPoint m_pressPos;
    QPoint m_dragPos;

    qreal m_hoverStrength = 0.0;
    qreal m_pressScale = 1.0;
    qreal m_blinkStrength = 0.0;

    QPropertyAnimation *hoverAnim;
    QPropertyAnimation *pressAnim;
    QPropertyAnimation *blinkAnim;
};

#include "main.moc"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);

    TimerWindow w;
    w.show();

    return app.exec();
}
