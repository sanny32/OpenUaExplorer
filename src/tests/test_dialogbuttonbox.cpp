// SPDX-FileCopyrightText: 2026 OpenUaExplorer contributors
// SPDX-License-Identifier: MIT

///
/// \file test_dialogbuttonbox.cpp
/// \brief Tests the standard dialog button sizing policy.
///

#include <QDialogButtonBox>
#include <QFont>
#include <QPushButton>
#include <QTest>

#include "application.h"
#include "suffixtranslator.h"
#include "widgets/dialogbuttonbox.h"

///
/// \brief Verifies DialogButtonBox sizing.
///
class TestDialogButtonBox : public QObject
{
    Q_OBJECT

private slots:
    void okAndCancelUseTheSameMinimumWidth();
    void applyKeepsItsNaturalWidth();
    void buttonWidthsFollowFontChanges();
    void languageChangeSparesRenamedButtons();
    void primaryButtonFollowsStandardPriority();
};

///
/// \brief Ok and Cancel both use the wider label's natural button width.
///
void TestDialogButtonBox::okAndCancelUseTheSameMinimumWidth()
{
    DialogButtonBox buttons;
    QFont font = buttons.font();
    font.setPixelSize(48);
    buttons.setFont(font);
    buttons.setStandardButtons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);

    QPushButton *ok = buttons.button(QDialogButtonBox::Ok);
    QPushButton *cancel = buttons.button(QDialogButtonBox::Cancel);
    QVERIFY(ok);
    QVERIFY(cancel);
    QVERIFY(cancel->fontMetrics().horizontalAdvance(cancel->text())
            > ok->fontMetrics().horizontalAdvance(ok->text()));
    QCOMPARE(ok->minimumWidth(), cancel->minimumWidth());
    QVERIFY(ok->minimumWidth() >= cancel->sizeHint().width());
}

///
/// \brief Apply remains content-sized instead of joining the Ok/Cancel pair.
///
void TestDialogButtonBox::applyKeepsItsNaturalWidth()
{
    DialogButtonBox buttons;
    buttons.setStandardButtons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel
                               | QDialogButtonBox::Apply);

    QPushButton *apply = buttons.button(QDialogButtonBox::Apply);
    QVERIFY(apply);
    QCOMPARE(apply->minimumWidth(), 0);
}

///
/// \brief Changing the inherited font recalculates the paired minimum width.
///
void TestDialogButtonBox::buttonWidthsFollowFontChanges()
{
    DialogButtonBox buttons;
    buttons.setStandardButtons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QPushButton *ok = buttons.button(QDialogButtonBox::Ok);
    QPushButton *cancel = buttons.button(QDialogButtonBox::Cancel);
    QVERIFY(ok);
    QVERIFY(cancel);
    const int initialWidth = ok->minimumWidth();

    QFont font = buttons.font();
    font.setPixelSize(48);
    buttons.setFont(font);

    QVERIFY(ok->minimumWidth() > initialWidth);
    QCOMPARE(ok->minimumWidth(), cancel->minimumWidth());
}

///
/// \brief Standard texts follow the language; a button its dialog renamed keeps that name.
///
void TestDialogButtonBox::languageChangeSparesRenamedButtons()
{
    DialogButtonBox buttons;
    buttons.setStandardButtons(QDialogButtonBox::Ok | QDialogButtonBox::Apply);
    QPushButton *ok = buttons.button(QDialogButtonBox::Ok);
    QPushButton *apply = buttons.button(QDialogButtonBox::Apply);
    QVERIFY(ok);
    QVERIFY(apply);
    apply->setText(QStringLiteral("Run"));

    TestTranslation::SuffixTranslator translator({"QPlatformTheme"});
    TestTranslation::switchLanguage(&translator, true);
    QCOMPARE(ok->text(), QStringLiteral("OK-xx"));
    QCOMPARE(apply->text(), QStringLiteral("Run"));

    TestTranslation::switchLanguage(&translator, false);
    QCOMPARE(ok->text(), QCoreApplication::translate("QPlatformTheme", "OK"));
    QCOMPARE(apply->text(), QStringLiteral("Run"));
}

///
/// \brief Exactly one standard button gets accent colouring and default status by priority.
///
void TestDialogButtonBox::primaryButtonFollowsStandardPriority()
{
    DialogButtonBox buttons;

    buttons.setStandardButtons(QDialogButtonBox::Apply | QDialogButtonBox::Cancel
                               | QDialogButtonBox::Ok);
    auto *ok = qobject_cast<ColoredPushButton *>(buttons.button(QDialogButtonBox::Ok));
    auto *apply = qobject_cast<ColoredPushButton *>(buttons.button(QDialogButtonBox::Apply));
    auto *cancel = qobject_cast<ColoredPushButton *>(buttons.button(QDialogButtonBox::Cancel));
    QVERIFY(ok && apply && cancel);
    QVERIFY(ok->isColored() && ok->isDefault());
    QVERIFY(!apply->isColored() && !apply->isDefault());
    QVERIFY(!cancel->isColored() && !cancel->isDefault());

    buttons.setPrimaryButton(QDialogButtonBox::Cancel);
    QVERIFY(!ok->isColored() && !ok->isDefault());
    QVERIFY(cancel->isColored() && cancel->isDefault());

    buttons.setStandardButtons(QDialogButtonBox::Apply | QDialogButtonBox::Close);
    apply = qobject_cast<ColoredPushButton *>(buttons.button(QDialogButtonBox::Apply));
    auto *close = qobject_cast<ColoredPushButton *>(buttons.button(QDialogButtonBox::Close));
    QVERIFY(apply && close);
    QVERIFY(apply->isColored() && apply->isDefault());
    QVERIFY(!close->isColored() && !close->isDefault());

    buttons.setStandardButtons(QDialogButtonBox::Cancel | QDialogButtonBox::Save);
    auto *save = qobject_cast<ColoredPushButton *>(buttons.button(QDialogButtonBox::Save));
    cancel = qobject_cast<ColoredPushButton *>(buttons.button(QDialogButtonBox::Cancel));
    QVERIFY(save && cancel);
    QVERIFY(save->isColored() && save->isDefault());
    QVERIFY(!cancel->isColored() && !cancel->isDefault());

    buttons.setStandardButtons(QDialogButtonBox::Close);
    close = qobject_cast<ColoredPushButton *>(buttons.button(QDialogButtonBox::Close));
    QVERIFY(close);
    QVERIFY(close->isColored() && close->isDefault());
}

int main(int argc, char *argv[])
{
    Application app(argc, argv);
    TestDialogButtonBox test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_dialogbuttonbox.moc"
