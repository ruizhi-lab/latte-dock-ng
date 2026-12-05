/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong <ruizhi.zhong88@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <QApplication>
#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>

int main(int argc, char **argv)
{
    QApplication application(argc, argv);
    if (argc != 2) {
        return 1;
    }

    QWidget window;
    window.setWindowTitle(QString::fromLocal8Bit(argv[1]));
    auto *layout = new QVBoxLayout(&window);
    layout->addWidget(new QLabel(QString::fromLocal8Bit(argv[1]), &window));
    window.resize(420, 300);
    window.show();
    return QApplication::exec();
}
