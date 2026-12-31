#pragma once

#include "core/MaterialCard.h"

#include <QWidget>

#include <map>
#include <vector>

class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QScrollArea;

namespace ms::gui {

// The material card, in the middle of the window: every property with its
// unit and where it came from. Each edit goes into the card at once; what
// cannot be is said, outlined, and stays off the card.
class CardView : public QWidget
{
    Q_OBJECT

public:
    explicit CardView(QWidget *parent = nullptr);

    const ms::core::MaterialCard &card() const { return m_card; }
    void setCard(const ms::core::MaterialCard &card);  // and shows it
    bool isEmpty() const;
    // What is typed and is not on the card, in words; empty when all is.
    QString problem() const;
    void showGroup(const QString &group);
    void setCanTake(bool can, const QString &why);

    // The groups in the order they stand, with how many values each has.
    std::vector<std::pair<QString, int>> groups() const;

signals:
    void edited();
    void newWanted();
    void openWanted();
    void saveWanted();
    void takeWanted();
    void weighWanted();
    void curveFileWanted();

private:
    struct Row {
        const ms::core::CardProperty *property = nullptr;
        QLineEdit *value = nullptr;
        QComboBox *unit = nullptr;    // null for a plain number or words
        QComboBox *kind = nullptr;    // null for words
        QLineEdit *from = nullptr;
    };
    void addGroup(QGridLayout *grid, int &line, const QString &group);
    void addCurve(QGridLayout *grid, int &line, const QString &group, const QString &label, const QString &hint,
                  QPlainTextEdit **edit, QComboBox **kind, QLineEdit **from, QWidget *extra);
    void read(const Row &row);
    void readCurves();
    void show(const Row &row);
    void showSaid();

    ms::core::MaterialCard m_card;
    std::vector<Row> m_rows;
    std::map<QString, QWidget *> m_heads;
    std::map<QString, QString> m_problems;  // by property key
    QStringList m_groups;
    QPlainTextEdit *m_plastic = nullptr, *m_elastic = nullptr;
    QComboBox *m_plasticKind = nullptr, *m_elasticKind = nullptr;
    QLineEdit *m_plasticFrom = nullptr, *m_elasticFrom = nullptr;
    QLabel *m_ready = nullptr, *m_said = nullptr;
    QPushButton *m_take = nullptr;
    QScrollArea *m_scroll = nullptr;
    bool m_showing = false;
};

} // namespace ms::gui
