#include "ui/Theme.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QProxyStyle>
#include <QStyleOption>
#include <QRegularExpression>
#include <QSettings>
#include <QStyleFactory>
#include <QWidget>
#include <map>

namespace theme {

namespace {

// clang-format off
const std::vector<Colors> kThemes = {
    // id, name, dark,
    // window, panel, base, raised, hover, checked, deep, line,   text, bright, dim, faint,   accent, onAccent,
    // timelineBg, trackBg, trackBgAlt, trackSelected, headerBg, headerSelected,   ruler, markerBar, corner, timecode, field,
    // videoClip, audioClip, clipSelected, clipText, cursor, playhead, region, waveform,   good, warn, bad, info, cue, key,   ink
    {"classic", "Classic", true,
     QColor(0x2d2d30), QColor(0x252527), QColor(0x252527), QColor(0x3a3a3e), QColor(0x46464c), QColor(0x4a5a74), QColor(0x1c1c1e), QColor(0x3a3a42),   QColor(0xdcdcdc), QColor(0xe6e6e8), QColor(0x9a9aa0), QColor(0x808086),   QColor(0x4a90e2), QColor(0xffffff),
     QColor(0x262628), QColor(0x3a3a3d), QColor(0x353538), QColor(0x464a52), QColor(0x303033), QColor(0x3c4048),   QColor(0x222224), QColor(0x2e2e32), QColor(0x1a1a1c), QColor(0x7fd8ff), QColor(0x1e1e20),
     QColor(0x3f5f8f), QColor(0x3f7a55), QColor(0xffa52e), QColor(0xdcdcdc), QColor(0xffffff), QColor(0xff5540), QColor(0x5a8cd8), QColor(0xa8e6b4),   QColor(0x4cd064), QColor(0xffd400), QColor(0xff5050), QColor(0x7fb8ff), QColor(0xc090ff), QColor(0xffb347),   QColor(0xffffff)},
    {"neon", "Neon Grid", true,
     QColor(0x120a20), QColor(0x0b0716), QColor(0x0e0919), QColor(0x23163b), QColor(0x2f1e50), QColor(0x4a1f6e), QColor(0x06040c), QColor(0x2a1b45),   QColor(0xe8e0ff), QColor(0xffffff), QColor(0x9a8cc4), QColor(0x6f6296),   QColor(0xff2bd6), QColor(0xffffff),
     QColor(0x0b0716), QColor(0x1a1030), QColor(0x160d2a), QColor(0x2b1748), QColor(0x140c26), QColor(0x2b1748),   QColor(0x08050f), QColor(0x120a20), QColor(0x06040c), QColor(0x00f0ff), QColor(0x0a0614),
     QColor(0x0e6f8a), QColor(0x8f1a78), QColor(0xf9f871), QColor(0xffffff), QColor(0x00f0ff), QColor(0xff2bd6), QColor(0x7a2bff), QColor(0xff9ef0),   QColor(0x39ff9c), QColor(0xf9f871), QColor(0xff3b6b), QColor(0x00f0ff), QColor(0xc77dff), QColor(0xf9f871),   QColor(0xffffff)},
    {"nightcity", "Night City", true,
     QColor(0x101114), QColor(0x08090b), QColor(0x0b0c0f), QColor(0x1c1e23), QColor(0x2a2d33), QColor(0x4a4510), QColor(0x040405), QColor(0x23262d),   QColor(0xe9e7d8), QColor(0xffffff), QColor(0x8a8d94), QColor(0x666970),   QColor(0xfcee0a), QColor(Qt::black),
     QColor(0x08090b), QColor(0x15171b), QColor(0x121418), QColor(0x1f1e16), QColor(0x101216), QColor(0x24231a),   QColor(0x050506), QColor(0x0e0f12), QColor(Qt::black), QColor(0xfcee0a), QColor(0x060708),
     QColor(0x087e8b), QColor(0xa3002a), QColor(0xfcee0a), QColor(0xffffff), QColor(0x02d7f2), QColor(0xff003c), QColor(0x02a8bd), QColor(0xffb3c1),   QColor(0x00ff9f), QColor(0xfcee0a), QColor(0xff003c), QColor(0x02d7f2), QColor(0xff4ff0), QColor(0xfcee0a),   QColor(0xffffff)},
    {"synthwave", "Synthwave Sunset", true,
     QColor(0x1f1238), QColor(0x170d2e), QColor(0x1a1033), QColor(0x2c1a52), QColor(0x3a2466), QColor(0x5a2a6a), QColor(0x0f0820), QColor(0x3a2566),   QColor(0xf5e9ff), QColor(0xffffff), QColor(0xa48cc9), QColor(0x7d68a3),   QColor(0xff8a3d), QColor(0x170d2e),
     QColor(0x170d2e), QColor(0x26174a), QColor(0x221443), QColor(0x3d2366), QColor(0x1e1240), QColor(0x3d2366),   QColor(0x120a26), QColor(0x1d1138), QColor(0x0f0820), QColor(0xffd36b), QColor(0x140b28),
     QColor(0xb03a7a), QColor(0xc4622a), QColor(0xffd36b), QColor(0xffffff), QColor(0xffd36b), QColor(0xff4f9a), QColor(0x7a4fd0), QColor(0xffd7b0),   QColor(0x6dffb0), QColor(0xffd36b), QColor(0xff4f6a), QColor(0x7fd4ff), QColor(0xd08cff), QColor(0xffd36b),   QColor(0xffffff)},
    {"arctic", "Arctic", true,
     QColor(0x2e3440), QColor(0x2a2f3a), QColor(0x2e3440), QColor(0x3b4252), QColor(0x434c5e), QColor(0x4c566a), QColor(0x1f232b), QColor(0x3b4252),   QColor(0xe5e9f0), QColor(0xeceff4), QColor(0x9aa3b5), QColor(0x7b8496),   QColor(0x88c0d0), QColor(0x2e3440),
     QColor(0x262b35), QColor(0x353c4a), QColor(0x313745), QColor(0x434c5e), QColor(0x2e3440), QColor(0x434c5e),   QColor(0x22262e), QColor(0x2a2f3a), QColor(0x1f232b), QColor(0x88c0d0), QColor(0x232831),
     QColor(0x5e81ac), QColor(0x5f8a50), QColor(0xebcb8b), QColor(0xeceff4), QColor(0xeceff4), QColor(0xbf616a), QColor(0x81a1c1), QColor(0xcfe3bf),   QColor(0xa3be8c), QColor(0xebcb8b), QColor(0xbf616a), QColor(0x88c0d0), QColor(0xb48ead), QColor(0xd08770),   QColor(0xffffff)},
    {"studio", "Studio Light", false,
     QColor(0xe9e9ec), QColor(0xf7f7f9), QColor(0xffffff), QColor(0xdcdce2), QColor(0xd0d0d8), QColor(0xb9cdf5), QColor(0xb4b4bc), QColor(0xc8c8d0),   QColor(0x1f1f24), QColor(Qt::black), QColor(0x5f5f68), QColor(0x7a7a84),   QColor(0x2f6fed), QColor(0xffffff),
     QColor(0xdcdce0), QColor(0xececf0), QColor(0xe4e4e9), QColor(0xcfd9ee), QColor(0xe2e2e7), QColor(0xcfd9ee),   QColor(0xf4f4f6), QColor(0xe6e6ea), QColor(0xf4f4f6), QColor(0x2f6fed), QColor(0xd4d4da),
     QColor(0x4b78c8), QColor(0x2f9a6a), QColor(0xff8a00), QColor(0xffffff), QColor(0x1f1f24), QColor(0xe0245e), QColor(0x7aa2f0), QColor(0xd8f5e6),   QColor(0x1f9d55), QColor(0xb07800), QColor(0xd0213f), QColor(0x1f6fd0), QColor(0x8040d0), QColor(0xd97a00),   QColor(Qt::black)},
    {"deepocean", "Deep Ocean", true,
     QColor(0x0f1e2a), QColor(0x0a151d), QColor(0x0c1822), QColor(0x22303b), QColor(0x33404a), QColor(0x1a585b), QColor(0x070e13), QColor(0x2e3b46),   QColor(0xd8eef2), QColor(0xecf6f8), QColor(0x7fa3ad), QColor(0x5d7b86),   QColor(0x2ec4b6), QColor(0x04201e),
     QColor(0x0a151d), QColor(0x1d2c37), QColor(0x162530), QColor(0x204a50), QColor(0x0d1a24), QColor(0x204a50),   QColor(0x081017), QColor(0x0e1b26), QColor(0x070e13), QColor(0x2ec4b6), QColor(0x091219),
     QColor(0x1f6f8b), QColor(0x2f7a5a), QColor(0xffc857), QColor(0xecf6f8), QColor(0xecf6f8), QColor(0xff5a5f), QColor(0x238a85), QColor(0xa8f0e0),   QColor(0x4cd6a0), QColor(0xffc857), QColor(0xff5a5f), QColor(0x7fd4ff), QColor(0xb39dff), QColor(0xffb347),   QColor(0xffffff)},
    {"sandstone", "Sandstone", false,
     QColor(0xefe6d8), QColor(0xf4eee4), QColor(0xf2ebe0), QColor(0xdcd4c7), QColor(0xcbc4b8), QColor(0xdfb49b), QColor(0xf8f4ed), QColor(0xd0c8bc),   QColor(0x2a2118), QColor(0x15100c), QColor(0x6e5f4e), QColor(0x958877),   QColor(0xc0582a), QColor(0xffffff),
     QColor(0xf4eee4), QColor(0xe1d8cb), QColor(0xe8dfd2), QColor(0xdabeab), QColor(0xf1eade), QColor(0xdabeab),   QColor(0xf6f1ea), QColor(0xf1e8dc), QColor(0xf8f4ed), QColor(0xc0582a), QColor(0xf5f0e8),
     QColor(0x5a7fa8), QColor(0x5e8a4a), QColor(0xe08a00), QColor(0x15100c), QColor(0x2a2118), QColor(0xd0213f), QColor(0xd08a67), QColor(0xd8ecd0),   QColor(0x3a8a4a), QColor(0xa86e00), QColor(0xc0302a), QColor(0x2a6ab0), QColor(0x8a4ab0), QColor(0xc06a00),   QColor(Qt::black)},
    {"terminal", "Terminal", true,
     QColor(0x050906), QColor(0x020403), QColor(0x030604), QColor(0x0c1a10), QColor(0x12301c), QColor(0x154a26), QColor(Qt::black), QColor(0x123320),   QColor(0xb8ffcf), QColor(0xe0ffe8), QColor(0x4e9c68), QColor(0x3a7a50),   QColor(0x33ff66), QColor(0x001a08),
     QColor(0x020403), QColor(0x08140c), QColor(0x061009), QColor(0x113a1f), QColor(0x060e09), QColor(0x113a1f),   QColor(Qt::black), QColor(0x050b07), QColor(Qt::black), QColor(0x33ff66), QColor(0x010302),
     QColor(0x16632f), QColor(0x7a5600), QColor(0xffb000), QColor(0xd8ffe2), QColor(0xffb000), QColor(0xff4040), QColor(0x1fa64a), QColor(0xffd27a),   QColor(0x33ff66), QColor(0xffb000), QColor(0xff4040), QColor(0x66ffcc), QColor(0x66ffcc), QColor(0xffb000),   QColor(0xffffff)},
    {"amber", "Amber Monitor", true,
     QColor(0x0a0700), QColor(0x040300), QColor(0x060400), QColor(0x1f1500), QColor(0x3a2600), QColor(0x5a3a00), QColor(Qt::black), QColor(0x3a2800),   QColor(0xffcc66), QColor(0xffe6b0), QColor(0xb07a1a), QColor(0x7a5410),   QColor(0xffb000), QColor(0x1a0f00),
     QColor(0x040300), QColor(0x140d00), QColor(0x100a00), QColor(0x3a2600), QColor(0x0c0800), QColor(0x3a2600),   QColor(Qt::black), QColor(0x0a0700), QColor(Qt::black), QColor(0xffb000), QColor(0x030200),
     QColor(0x7a5000), QColor(0x5a3a10), QColor(0xfff4d6), QColor(0xffe6b0), QColor(0xfff4d6), QColor(0xff5a1f), QColor(0xc07a00), QColor(0xffd27a),   QColor(0xffcc33), QColor(0xfff07a), QColor(0xff4a1f), QColor(0xffd27a), QColor(0xffe08a), QColor(0xfff4d6),   QColor(0xffffff)},
    {"dosblue", "DOS Blue", true,
     QColor(0x0000aa), QColor(0x000088), QColor(0x000077), QColor(0x0000cc), QColor(0x2a2ad0), QColor(0x00aaaa), QColor(0x000055), QColor(0x5555ff),   QColor(0xe0e0e0), QColor(0xffffff), QColor(0x9a9ad8), QColor(0x6a6ac0),   QColor(0x55ffff), QColor(Qt::black),
     QColor(0x000077), QColor(0x0000a0), QColor(0x000090), QColor(0x1a1ac8), QColor(0x000088), QColor(0x1a1ac8),   QColor(0x000055), QColor(0x000077), QColor(0x000055), QColor(0xffff55), QColor(0x000066),
     QColor(0x008888), QColor(0x008a00), QColor(0xffff55), QColor(0xffffff), QColor(0xffffff), QColor(0xff5555), QColor(0x5555ff), QColor(0xaaffaa),   QColor(0x55ff55), QColor(0xffff55), QColor(0xff5555), QColor(0x55ffff), QColor(0xff55ff), QColor(0xffff55),   QColor(0xffffff)},
    {"teletext", "Teletext", true,
     QColor(Qt::black), QColor(Qt::black), QColor(Qt::black), QColor(0x0000c0), QColor(0x0000ff), QColor(0x0000ff), QColor(Qt::black), QColor(0x0000ff),   QColor(0xffffff), QColor(0xffffff), QColor(0x00c8c8), QColor(0x5a5aff),   QColor(0x00ffff), QColor(Qt::black),
     QColor(Qt::black), QColor(0x00002a), QColor(0x000018), QColor(0x00005a), QColor(Qt::black), QColor(0x00005a),   QColor(Qt::black), QColor(0x0000a0), QColor(Qt::black), QColor(0xffff00), QColor(Qt::black),
     QColor(0x0000ff), QColor(0x00a000), QColor(0xffff00), QColor(0xffffff), QColor(0xffffff), QColor(0xff0000), QColor(0xff00ff), QColor(0x00ffff),   QColor(0x00ff00), QColor(0xffff00), QColor(0xff0000), QColor(0x00ffff), QColor(0xff00ff), QColor(0xffff00),   QColor(0xffffff)},
    {"plasma", "Plasma Display", true,
     QColor(0x0a0200), QColor(0x070100), QColor(0x080200), QColor(0x1e1614), QColor(0x2f2826), QColor(0x602109), QColor(0x040100), QColor(0x2a2321),   QColor(0xffa070), QColor(0xffd0b8), QColor(0xa8481c), QColor(0x793314),   QColor(0xff5a1a), QColor(0x1a0500),
     QColor(0x070100), QColor(0x19110f), QColor(0x110a08), QColor(0x472011), QColor(0x080200), QColor(0x472011),   QColor(0x060100), QColor(0x090200), QColor(0x040100), QColor(0xff5a1a), QColor(0x060100),
     QColor(0x8a2a08), QColor(0x5a3000), QColor(0xffd0a0), QColor(0xffd0b8), QColor(0xffd0b8), QColor(0xffe0c0), QColor(0xa93b11), QColor(0xffb080),   QColor(0xffa040), QColor(0xffd0a0), QColor(0xffffff), QColor(0xffb080), QColor(0xffd0a0), QColor(0xffd0a0),   QColor(0xffffff)},
    {"homemicro", "Home Micro", true,
     QColor(0x40318d), QColor(0x2d2263), QColor(0x332771), QColor(0x4f4196), QColor(0x5d509e), QColor(0x6358b0), QColor(0x1d163f), QColor(0x594c9c),   QColor(0xd8d4ff), QColor(0xeceaff), QColor(0x9c94dc), QColor(0x8076c4),   QColor(0xa59ff0), QColor(0x20185a),
     QColor(0x2d2263), QColor(0x4b3d94), QColor(0x463790), QColor(0x5d51a6), QColor(0x362a78), QColor(0x5d51a6),   QColor(0x231b4e), QColor(0x3a2c7f), QColor(0x1d163f), QColor(0xa59ff0), QColor(0x261d55),
     QColor(0x5a7ab0), QColor(0x5a8a4a), QColor(0xe6e66a), QColor(0xeceaff), QColor(0xeceaff), QColor(0xff7070), QColor(0x8278cd), QColor(0xc8f0a0),   QColor(0x9ae66a), QColor(0xe6e66a), QColor(0xff7070), QColor(0x9adcff), QColor(0xe69aff), QColor(0xe6e66a),   QColor(0xffffff)},
    {"pocketlcd", "Pocket LCD", false,
     QColor(0x9bbc0f), QColor(0xb9d057), QColor(0xafc93f), QColor(0x8fad0e), QColor(0x84a00d), QColor(0x769c1b), QColor(0xd2e193), QColor(0x87a40d),   QColor(0x0f380f), QColor(0x081c08), QColor(0x306230), QColor(0x507d26),   QColor(0x306230), QColor(0x9bbc0f),
     QColor(0xb9d057), QColor(0x92b10e), QColor(0x96b60f), QColor(0x7ea115), QColor(0xaac633), QColor(0x7ea115),   QColor(0xc8da7b), QColor(0xa5c327), QColor(0xd2e193), QColor(0x306230), QColor(0xc3d76f),
     QColor(0x5a8a20), QColor(0x4a7a30), QColor(0x0f380f), QColor(0x081c08), QColor(0x0f380f), QColor(0x0f380f), QColor(0x558224), QColor(0xc4dc6a),   QColor(0x0f380f), QColor(0x306230), QColor(0x0f380f), QColor(0x306230), QColor(0x0f380f), QColor(0x0f380f),   QColor(Qt::black)},
    {"lineprinter", "Line Printer", false,
     QColor(0xf6f4ea), QColor(0xf9f7f0), QColor(0xf8f6ee), QColor(0xe2e0d7), QColor(0xd1cfc7), QColor(0xafc4ac), QColor(0xfbfaf6), QColor(0xd6d4cc),   QColor(0x1a1a1a), QColor(0x0d0d0d), QColor(0x5a5a52), QColor(0x898880),   QColor(0x2a6a3a), QColor(0xffffff),
     QColor(0xf9f7f0), QColor(0xe7e5dc), QColor(0xefede3), QColor(0xc1ccbc), QColor(0xf7f6ed), QColor(0xc1ccbc),   QColor(0xfaf9f3), QColor(0xf7f5ec), QColor(0xfbfaf6), QColor(0x2a6a3a), QColor(0xfaf8f2),
     QColor(0x6a8aa8), QColor(0x6a9a6a), QColor(0xc08a00), QColor(0x0d0d0d), QColor(0x1a1a1a), QColor(0xc02020), QColor(0x719a78), QColor(0xcfe6cf),   QColor(0x2a7a3a), QColor(0xa07000), QColor(0xc02020), QColor(0x2a5a9a), QColor(0x7a3a9a), QColor(0xa06000),   QColor(Qt::black)},
    {"vector", "Vector Arcade", true,
     QColor(Qt::black), QColor(Qt::black), QColor(Qt::black), QColor(0x141414), QColor(0x262626), QColor(0x515559), QColor(Qt::black), QColor(0x212121),   QColor(0xc8dcff), QColor(0xe4eeff), QColor(0x5a7aa0), QColor(0x3f5570),   QColor(0xe8f4ff), QColor(Qt::black),
     QColor(Qt::black), QColor(0x0f0f0f), QColor(0x080808), QColor(0x3a3d3f), QColor(Qt::black), QColor(0x3a3d3f),   QColor(Qt::black), QColor(Qt::black), QColor(Qt::black), QColor(0xe8f4ff), QColor(Qt::black),
     QColor(0x1a4a7a), QColor(0x3a6a3a), QColor(0xff3df0), QColor(0xe4eeff), QColor(0xe4eeff), QColor(0xff3d5a), QColor(0x979fa6), QColor(0x9ae8ff),   QColor(0x5aff9a), QColor(0xfff05a), QColor(0xff3d5a), QColor(0x5ad8ff), QColor(0xff3df0), QColor(0xfff05a),   QColor(0xffffff)},
    {"ninetyfive", "Ninety-Five", false,
     QColor(0xc0c0c0), QColor(0xc0c0c0), QColor(0xffffff), QColor(0xc0c0c0), QColor(0xdcdcdc), QColor(0xb0b0b0), QColor(0x808080), QColor(0x808080),   QColor(Qt::black), QColor(Qt::black), QColor(0x404040), QColor(0x808080),   QColor(0x000080), QColor(0xffffff),
     QColor(0xa0a0a0), QColor(0xc0c0c0), QColor(0xb8b8b8), QColor(0xdcdcdc), QColor(0xc0c0c0), QColor(0xdcdcdc),   QColor(0xd4d4d4), QColor(0xc8c8c8), QColor(0xc0c0c0), QColor(0x000080), QColor(0xffffff),
     QColor(0x1c3c8c), QColor(0x008080), QColor(0xd06000), QColor(0xffffff), QColor(Qt::black), QColor(0xff0000), QColor(0x008080), QColor(0xb8f8f8),   QColor(0x008000), QColor(0x808000), QColor(0xc00000), QColor(0x000080), QColor(0x800080), QColor(0xc06000),   QColor(Qt::black)},
    {"luna", "Luna", false,
     QColor(0xece9d8), QColor(0xf1efe2), QColor(0xffffff), QColor(0xf4f3ee), QColor(0xfdf3d4), QColor(0xc1d2ee), QColor(0xaca899), QColor(0xaca899),   QColor(Qt::black), QColor(Qt::black), QColor(0x555555), QColor(0x8a8778),   QColor(0x316ac5), QColor(0xffffff),
     QColor(0xd6d3c4), QColor(0xf1efe2), QColor(0xe8e5d6), QColor(0xc1d2ee), QColor(0xece9d8), QColor(0xc1d2ee),   QColor(0xf6f5ee), QColor(0xe3e0d0), QColor(0xece9d8), QColor(0x0a246a), QColor(0xffffff),
     QColor(0x245edb), QColor(0x3c8f3c), QColor(0xf8b330), QColor(0xffffff), QColor(Qt::black), QColor(0xe0301e), QColor(0x316ac5), QColor(0xd8f5d0),   QColor(0x2f9a2f), QColor(0xb07800), QColor(0xd0211d), QColor(0x245edb), QColor(0x8040d0), QColor(0xe08000),   QColor(Qt::black)},
    {"platinum", "Platinum", false,
     QColor(0xdddddd), QColor(0xeeeeee), QColor(0xffffff), QColor(0xdddddd), QColor(0xcccccc), QColor(0xbbbbdd), QColor(0x999999), QColor(0x999999),   QColor(Qt::black), QColor(Qt::black), QColor(0x555555), QColor(0x888888),   QColor(0x5555bb), QColor(0xffffff),
     QColor(0xcccccc), QColor(0xe6e6e6), QColor(0xdddddd), QColor(0xccccff), QColor(0xdddddd), QColor(0xccccff),   QColor(0xeeeeee), QColor(0xdddddd), QColor(0xdddddd), QColor(0x333399), QColor(0xffffff),
     QColor(0x6666aa), QColor(0x669966), QColor(0xff9900), QColor(0xffffff), QColor(Qt::black), QColor(0xdd2222), QColor(0x6666cc), QColor(0xddeedd),   QColor(0x228822), QColor(0xaa7700), QColor(0xcc2222), QColor(0x3333aa), QColor(0x884499), QColor(0xdd7700),   QColor(Qt::black)},
    {"workbench", "Workbench", true,
     QColor(0x0055aa), QColor(0x004c99), QColor(0x004a94), QColor(0x0060bb), QColor(0x1a6ec4), QColor(0xff8800), QColor(0x002a55), QColor(0x6699cc),   QColor(0xffffff), QColor(0xffffff), QColor(0xc0d4ea), QColor(0x8aa8cc),   QColor(0xff8800), QColor(0x000022),
     QColor(0x004488), QColor(0x0055aa), QColor(0x004d9c), QColor(0x1a6ec4), QColor(0x004c99), QColor(0x1a6ec4),   QColor(0x003a77), QColor(0x004488), QColor(0x002a55), QColor(0xff8800), QColor(0x003a77),
     QColor(0x1b2a55), QColor(0xc06000), QColor(0xffffff), QColor(0xffffff), QColor(0xffffff), QColor(0xff8800), QColor(0xff8800), QColor(0xffd9a8),   QColor(0x66ff66), QColor(0xffcc00), QColor(0xff4444), QColor(0xffffff), QColor(0xffaaff), QColor(0xff8800),   QColor(0xffffff)},
    {"workstation", "Workstation", false,
     QColor(0xaaaaaa), QColor(0xb4b4b4), QColor(0xffffff), QColor(0xaaaaaa), QColor(0xc8c8c8), QColor(0xffffff), QColor(0x555555), QColor(0x555555),   QColor(Qt::black), QColor(Qt::black), QColor(0x333333), QColor(0x666666),   QColor(0x333333), QColor(0xffffff),
     QColor(0x888888), QColor(0xaaaaaa), QColor(0xa0a0a0), QColor(0xc8c8c8), QColor(0xaaaaaa), QColor(0xcccccc),   QColor(0xbbbbbb), QColor(0x999999), QColor(0x555555), QColor(Qt::black), QColor(0xffffff),
     QColor(0x555555), QColor(0x4a6a4a), QColor(0xffffff), QColor(0xffffff), QColor(Qt::black), QColor(0xcc0000), QColor(0x333333), QColor(0xdddddd),   QColor(0x1a7a1a), QColor(0x8a6a00), QColor(0xb00000), QColor(0x222222), QColor(0x553377), QColor(0xb05a00),   QColor(Qt::black)},
    {"tracker", "Tracker", false,
     QColor(0xd8d8d8), QColor(0xe0e0e0), QColor(0xffffff), QColor(0xdcdcdc), QColor(0xc8c8c8), QColor(0xffcb00), QColor(0x989898), QColor(0x989898),   QColor(Qt::black), QColor(Qt::black), QColor(0x505050), QColor(0x808080),   QColor(0x3b6ec8), QColor(0xffffff),
     QColor(0xbdbdbd), QColor(0xdedede), QColor(0xd4d4d4), QColor(0xfff0b0), QColor(0xd8d8d8), QColor(0xffe680),   QColor(0xececec), QColor(0xcfcfcf), QColor(0xd8d8d8), QColor(Qt::black), QColor(0xffffff),
     QColor(0x4a6fa5), QColor(0x5a8a5a), QColor(0xffcb00), QColor(0xffffff), QColor(Qt::black), QColor(0xdd2222), QColor(0x3b6ec8), QColor(0xdff0df),   QColor(0x2a8a2a), QColor(0xa07000), QColor(0xc82020), QColor(0x3b6ec8), QColor(0x8040c0), QColor(0xd08000),   QColor(Qt::black)},
};
// clang-format on

size_t g_current = 0;

// "@dim" -> the theme's colour of that name.
const std::map<QString, QColor Colors::*>& names()
{
    static const std::map<QString, QColor Colors::*> m = {
        {QStringLiteral("window"), &Colors::window}, {QStringLiteral("panel"), &Colors::panel}, {QStringLiteral("base"), &Colors::base},
        {QStringLiteral("raised"), &Colors::raised}, {QStringLiteral("hover"), &Colors::hover}, {QStringLiteral("checked"), &Colors::checked},
        {QStringLiteral("deep"), &Colors::deep}, {QStringLiteral("line"), &Colors::line}, {QStringLiteral("text"), &Colors::text},
        {QStringLiteral("bright"), &Colors::bright}, {QStringLiteral("dim"), &Colors::dim}, {QStringLiteral("faint"), &Colors::faint},
        {QStringLiteral("accent"), &Colors::accent}, {QStringLiteral("onAccent"), &Colors::onAccent}, {QStringLiteral("field"), &Colors::field},
        {QStringLiteral("good"), &Colors::good}, {QStringLiteral("warn"), &Colors::warn}, {QStringLiteral("bad"), &Colors::bad},
        {QStringLiteral("info"), &Colors::info}, {QStringLiteral("cue"), &Colors::cue}, {QStringLiteral("key"), &Colors::key},
        {QStringLiteral("clipSelected"), &Colors::clipSelected}, {QStringLiteral("timecode"), &Colors::timecode}};
    return m;
}

// How a theme draws tick boxes and option buttons: flat (rounded, in the theme's colours), square (the text-mode
// themes), sunken (a white well with 3D edges), Luna's (blue-edged, a green tick) or bevelled (black-edged, grey).
enum class Box { Flat, Square, Sunken, Luna, Bevel };
Box boxStyle()
{
    const QLatin1String id(c().id);
    if (id == QLatin1String("ninetyfive"))
        return Box::Sunken;
    if (id == QLatin1String("luna"))
        return Box::Luna;
    if (id == QLatin1String("platinum") || id == QLatin1String("workstation") || id == QLatin1String("tracker"))
        return Box::Bevel;
    if (id == QLatin1String("terminal") || id == QLatin1String("amber") || id == QLatin1String("dosblue") || id == QLatin1String("teletext")
        || id == QLatin1String("plasma") || id == QLatin1String("homemicro") || id == QLatin1String("pocketlcd")
        || id == QLatin1String("lineprinter") || id == QLatin1String("vector") || id == QLatin1String("workbench"))
        return Box::Square;
    return Box::Flat;
}

// Fusion, with tick boxes (and the retro themes' option buttons) in the theme's colours (Fusion's own outline is a
// darker shade of the window: lost on dark themes).
class Style : public QProxyStyle {
public:
    using QProxyStyle::QProxyStyle;
    void drawPrimitive(PrimitiveElement pe, const QStyleOption* opt, QPainter* p, const QWidget* w) const override
    {
        const Box kind = boxStyle();
        const bool tick = pe == PE_IndicatorCheckBox || pe == PE_IndicatorItemViewItemCheck;
        const bool radio = pe == PE_IndicatorRadioButton && kind != Box::Flat && kind != Box::Square;
        if (!tick && !radio) {
            QProxyStyle::drawPrimitive(pe, opt, p, w);
            return;
        }
        const Colors& t = c();
        const bool on = opt->state & State_On, partial = opt->state & State_NoChange, enabled = opt->state & State_Enabled,
                   hover = opt->state & State_MouseOver;
        const int side = std::min(opt->rect.width(), opt->rect.height()) - 2;
        const QRect box(opt->rect.x() + (opt->rect.width() - side) / 2, opt->rect.y() + (opt->rect.height() - side) / 2, side, side);
        const QRectF r = QRectF(box).adjusted(0.5, 0.5, -0.5, -0.5);
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        QColor mark = enabled ? t.onAccent : t.faint;
        if (kind == Box::Flat || kind == Box::Square) {
            p->setPen(QPen(!enabled ? t.faint : hover ? t.accent : t.dim, 1.2));
            p->setBrush((on || partial) && enabled ? t.accent : t.base);
            p->drawRoundedRect(r, kind == Box::Flat ? 2 : 0, kind == Box::Flat ? 2 : 0);
        } else {
            QLinearGradient bevel(r.topLeft(), r.bottomRight());
            bevel.setColorAt(0, Qt::white);
            bevel.setColorAt(1, QColor(0xc8c8c8));
            const QBrush fill = !enabled ? QBrush(QColor(0xd4d4d4)) : kind == Box::Bevel ? QBrush(bevel) : QBrush(Qt::white);
            const QColor edge = kind == Box::Luna ? (hover && enabled ? QColor(0xf8b330) : QColor(0x1c5180)) : Qt::black;
            mark = !enabled ? QColor(0x808080) : kind == Box::Luna ? QColor(0x21a121) : QColor(Qt::black);
            if (kind == Box::Sunken) { // grey and dark grey edges top-left, white and light grey bottom-right
                p->setPen(Qt::NoPen);
                p->setBrush(fill);
                radio ? p->drawEllipse(r) : p->drawRect(r);
                const std::pair<QColor, QColor> rings[] = {{QColor(0x808080), Qt::white}, {QColor(0x404040), QColor(0xdfdfdf)}};
                QRectF ring = r;
                for (const auto& [dark, light] : rings) {
                    p->setPen(QPen(dark, 1));
                    radio ? p->drawArc(ring, 45 * 16, 180 * 16) : p->drawPolyline(QList<QPointF>{ring.bottomLeft(), ring.topLeft(), ring.topRight()});
                    p->setPen(QPen(light, 1));
                    radio ? p->drawArc(ring, 225 * 16, 180 * 16) : p->drawPolyline(QList<QPointF>{ring.topRight(), ring.bottomRight(), ring.bottomLeft()});
                    ring.adjust(1, 1, -1, -1);
                }
            } else {
                p->setPen(QPen(edge, 1));
                p->setBrush(fill);
                radio ? p->drawEllipse(r) : p->drawRect(r);
            }
            if (radio) {
                if (on) {
                    p->setPen(Qt::NoPen);
                    p->setBrush(mark);
                    p->drawEllipse(r.center(), side * 0.2, side * 0.2);
                }
                p->restore();
                return;
            }
        }
        p->setPen(QPen(mark, std::max(1.5, side / 7.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (on) {
            const QPointF a(r.left() + r.width() * 0.22, r.top() + r.height() * 0.52), b(r.left() + r.width() * 0.42, r.top() + r.height() * 0.72),
                c2(r.left() + r.width() * 0.78, r.top() + r.height() * 0.3);
            p->drawPolyline(QList<QPointF>{a, b, c2});
        } else if (partial) {
            p->drawLine(QPointF(r.left() + r.width() * 0.25, r.center().y()), QPointF(r.right() - r.width() * 0.25, r.center().y()));
        }
        p->restore();
    }
};

const char* kSheetProperty = "themeSheet";
const char* kIconProperty = "themeIcon";

} // namespace

const std::vector<Colors>& themes()
{
    return kThemes;
}

const Colors& c()
{
    return kThemes[g_current];
}

QString css(const QString& sheet)
{
    static const QRegularExpression token(QStringLiteral("@([A-Za-z]+)"));
    QString out;
    qsizetype last = 0;
    for (auto m = token.globalMatch(sheet); m.hasNext();) {
        const auto hit = m.next();
        out += sheet.mid(last, hit.capturedStart() - last);
        auto it = names().find(hit.captured(1));
        out += it != names().end() ? (c().*(it->second)).name() : hit.captured(0);
        last = hit.capturedEnd();
    }
    return out + sheet.mid(last);
}

void style(QWidget* w, const QString& sheet)
{
    w->setProperty(kSheetProperty, sheet);
    w->setStyleSheet(css(sheet));
}

// The retro themes' own looks on top of their colours, with small type so more fits in the window: buttons, tabs, boxes,
// menus and number boxes in the style of an old screen or desktop.

// The arrows of a number box's buttons, in a colour (a style sheet draws only pictures there): made once, kept in the
// temporary folder.
QString arrow(const char* colour, bool up)
{
    const QString path = QDir::temp().filePath(QStringLiteral("mvp-theme/%1-%2.png").arg(up ? QStringLiteral("up") : QStringLiteral("down"),
                                                                                         QString::fromLatin1(colour + 1)));
    if (!QFileInfo::exists(path)) {
        QDir().mkpath(QFileInfo(path).path());
        QPixmap pm(14, 8);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QLatin1String(colour)));
        p.drawPolygon(up ? QPolygonF{{0.5, 7.5}, {13.5, 7.5}, {7, 0.5}} : QPolygonF{{0.5, 0.5}, {13.5, 0.5}, {7, 7.5}});
        p.end();
        pm.save(path);
    }
    return QDir::fromNativeSeparators(path);
}

// Number boxes: the box (`box`: its border declarations), its two buttons on the right and their arrows.
QString spin(const char* field, const char* text, const char* box, const char* button, const char* buttonEdge, const char* arrowColour,
             const char* hover)
{
    const auto s = [](const char* x) { return QLatin1String(x); };
    return QStringLiteral(
               "QSpinBox, QDoubleSpinBox { background: %1; color: %2; %3; border-radius: 0; padding: 1px 16px 1px 3px; }"
               "QSpinBox::up-button, QDoubleSpinBox::up-button { subcontrol-origin: border; subcontrol-position: top right; width: 14px;"
               " background: %4; %5; }"
               "QSpinBox::down-button, QDoubleSpinBox::down-button { subcontrol-origin: border; subcontrol-position: bottom right; width: 14px;"
               " background: %4; %5; }"
               "QSpinBox::up-button:hover, QDoubleSpinBox::up-button:hover, QSpinBox::down-button:hover, QDoubleSpinBox::down-button:hover"
               " { background: %8; }"
               "QSpinBox::up-arrow, QDoubleSpinBox::up-arrow { image: url(\"%6\"); width: 7px; height: 4px; }"
               "QSpinBox::down-arrow, QDoubleSpinBox::down-arrow { image: url(\"%7\"); width: 7px; height: 4px; }")
        .arg(s(field), s(text), s(box), s(button), s(buttonEdge), arrow(arrowColour, true), arrow(arrowColour, false), s(hover));
}

// Drop-down menus: the panel (`edge`: its border declarations), the entry under the mouse, separators.
QString menu(const char* bg, const char* text, const char* edge, const char* hot, const char* onHot, const char* line, const char* disabled,
             const char* heading)
{
    const auto s = [](const char* x) { return QLatin1String(x); };
    return QStringLiteral("QMenu { background: %1; color: %2; %3; padding: 2px; }"
                          "QMenu::item { background: transparent; padding: 4px 24px 4px 26px; }"
                          "QMenu::item:selected { background: %4; color: %5; }"
                          "QMenu::item:disabled { color: %7; }"
                          "QMenu::separator { height: 1px; background: %6; margin: 3px 6px; }"
                          "QLabel#menuHeading { color: %8; }")
        .arg(s(bg), s(text), s(edge), s(hot), s(onHot), s(line), s(disabled), s(heading));
}

// The text-mode ones (Terminal, Amber Monitor, DOS Blue, Teletext): monospace everywhere, square corners and outlines,
// and the "hot" colour for whatever is on.
struct Mono {
    const char *font, *bg, *fg, *onFg, *outline, *hover, *hot, *onHot, *text, *field, *disabled, *frame;
};
QString mono(const Mono& m)
{
    const auto s = [](const char* x) { return QLatin1String(x); };
    const QString edge = QStringLiteral("border: 1px solid %1").arg(s(m.fg)), buttonEdge = QStringLiteral("border: none; border-left: 1px solid %1").arg(s(m.outline)),
                  box = QStringLiteral("border: 1px solid %1").arg(s(m.outline));
    return QStringLiteral(
               "* { font-family: %1; font-size: 8.5pt; }"
               "QMainWindow, QDialog { background: %2; }"
               "QMenuBar { background: %2; color: %3; border-bottom: 1px solid %3; }"
               "QMenuBar::item:selected { background: %3; color: %4; }"
               "QTabWidget::pane { border: 1px solid %5; background: %2; }"
               "QTabBar::tab { background: %2; color: %11; padding: 3px 12px; border: 1px solid %5; margin-right: -1px; }"
               "QTabBar::tab:selected { background: %3; color: %4; border-color: %3; }"
               "QTabBar::tab:last, QTabBar::tab:only-one { margin-right: 0; }" // (the overlap clipped the last tab's right edge)
               "QPushButton { background: %2; color: %3; border: 1px solid %3; border-radius: 0; padding: 3px 12px; }"
               "QPushButton:hover { background: %3; color: %4; }"
               "QPushButton:disabled { color: %11; border-color: %6; }"
               "QToolBar#transport { background: %2; border-top: 1px dashed %5; border-bottom: 1px dashed %5; }"
               "QToolBar#transport QToolButton { color: %3; border-radius: 0; }"
               "QToolBar#transport QToolButton:hover { background: %6; }"
               "QToolButton:checked, QToolBar#transport QToolButton:checked { background: %7; color: %8; border-radius: 0; }"
               "QComboBox, QLineEdit { background: %10; border: 1px solid %5; border-radius: 0; color: %9; padding: 2px 6px; }"
               "QComboBox:hover, QLineEdit:focus { border-color: %7; }"
               "QSplitter::handle { background: %5; }"
               "QScrollBar:vertical, QScrollBar:horizontal { background: %2; border: 1px solid %6; }"
               "QScrollBar::handle { background: %5; min-height: 20px; min-width: 20px; }"
               "QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }"
               "QFrame[frameShape=\"1\"] { border: %12 %3; border-radius: 0; }"
               "QListWidget, QTreeView, QTreeWidget { background: %10; border: 1px solid %6; }"
               "QListWidget::item:selected, QTreeView::item:selected { background: %7; color: %8; }")
               .arg(s(m.font), s(m.bg), s(m.fg), s(m.onFg), s(m.outline), s(m.hover), s(m.hot), s(m.onHot), s(m.text), s(m.field),
                    s(m.disabled), s(m.frame))
        + menu(m.bg, m.text, edge.toLatin1().constData(), m.fg, m.onFg, m.outline, m.disabled, m.hot)
        + spin(m.field, m.text, box.toLatin1().constData(), m.bg, buttonEdge.toLatin1().constData(), m.fg, m.hover);
}

const char* const kMonoFont = "\"Cascadia Code\", \"Consolas\", \"DejaVu Sans Mono\", monospace";
// A sunken edge: dark top-left, light bottom-right.
const char* const kSunken95 = "border-width: 2px; border-style: solid; border-color: #808080 #ffffff #ffffff #808080";

// Ninety-Five: the 3D look of mid-90s desktops, navy for what's picked.
const char* const kNinetyFiveLook =
    "* { font-family: \"Microsoft Sans Serif\", \"Tahoma\", \"DejaVu Sans\"; font-size: 8pt; }"
    "QMainWindow, QDialog { background: #c0c0c0; }"
    "QMenuBar { background: #c0c0c0; color: #000000; border-bottom: 1px solid #808080; }"
    "QMenuBar::item:selected { background: #000080; color: #ffffff; }"
    "QTabWidget::pane { border-width: 2px; border-style: solid; border-color: #ffffff #404040 #404040 #ffffff; background: #c0c0c0; }"
    "QTabBar::tab { background: #c0c0c0; color: #000000; padding: 3px 10px; margin-top: 2px; border-width: 2px 2px 0 2px; border-style: solid;"
    " border-color: #ffffff #404040 #c0c0c0 #ffffff; border-top-left-radius: 3px; border-top-right-radius: 3px; }"
    "QTabBar::tab:selected { background: #c0c0c0; color: #000000; margin-top: 0; border-bottom: 0px solid #c0c0c0; }"
    "QPushButton { background: #c0c0c0; color: #000000; border-width: 2px; border-style: solid; border-color: #ffffff #404040 #404040 #ffffff;"
    " border-radius: 0; padding: 3px 10px; }"
    "QPushButton:pressed, QPushButton:checked { border-color: #404040 #ffffff #ffffff #404040; }"
    "QPushButton:disabled { color: #808080; }"
    "QToolBar#transport { background: #c0c0c0; border-top: 1px solid #ffffff; border-bottom: 1px solid #808080; }"
    "QToolBar#transport QToolButton:hover { background: #d4d4d4; }"
    "QToolButton:checked, QToolBar#transport QToolButton:checked { background: #e4e4e4; color: #000000; border-width: 1px; border-style: solid;"
    " border-color: #808080 #ffffff #ffffff #808080; border-radius: 0; }"
    "QComboBox, QLineEdit { background: #ffffff; color: #000000; border-width: 2px; border-style: solid;"
    " border-color: #808080 #ffffff #ffffff #808080; border-radius: 0; padding: 1px 3px; }"
    "QSplitter::handle { background: #c0c0c0; }"
    "QScrollBar:vertical, QScrollBar:horizontal { background: #e0e0e0; border: none; }"
    "QScrollBar::handle { background: #c0c0c0; border-width: 2px; border-style: solid; border-color: #ffffff #404040 #404040 #ffffff;"
    " min-height: 20px; min-width: 20px; }"
    "QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }"
    "QListWidget, QTreeView, QTreeWidget { background: #ffffff; color: #000000; border-width: 2px; border-style: solid;"
    " border-color: #808080 #ffffff #ffffff #808080; }"
    "QListWidget::item:selected, QTreeView::item:selected { background: #000080; color: #ffffff; }"
    "QHeaderView::section { background: #c0c0c0; color: #000000; padding: 2px 4px; border-width: 1px; border-style: solid;"
    " border-color: #ffffff #808080 #808080 #ffffff; }";

// Luna: early-2000s blue and beige. A blue menu bar, soft gradients, rounded blue-edged buttons that glow orange under
// the mouse, an orange line on the open tab.
const char* const kLunaLook =
    "* { font-family: \"Tahoma\", \"Verdana\", \"DejaVu Sans\"; font-size: 8pt; }"
    "QMainWindow, QDialog { background: #ece9d8; }"
    "QMenuBar { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #2f71e8, stop:0.5 #245edb, stop:1 #1941a5); color: #ffffff;"
    " border-bottom: 1px solid #0a246a; }"
    "QMenuBar::item { background: transparent; }"
    "QMenuBar::item:selected { background: #3c9a3c; color: #ffffff; }"
    "QTabWidget::pane { border: 1px solid #919b9c; background: #fcfcfe; }"
    "QTabBar::tab { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ffffff, stop:1 #e3e0d0); color: #000000; padding: 3px 10px;"
    " margin-top: 2px; border: 1px solid #919b9c; border-bottom: none; border-top-left-radius: 3px; border-top-right-radius: 3px; }"
    "QTabBar::tab:hover { border-top: 2px solid #ffc83c; }"
    "QTabBar::tab:selected { background: #fcfcfe; color: #000000; margin-top: 0; border-top: 3px solid #e68b2c; border-bottom: none; }"
    "QPushButton { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ffffff, stop:0.85 #f0f0ea, stop:1 #d6d0c5); color: #000000;"
    " border: 1px solid #003c74; border-radius: 3px; padding: 3px 12px; }"
    "QPushButton:hover { border-color: #e59700; }"
    "QPushButton:pressed, QPushButton:checked { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #e5e4de, stop:1 #f2f1ea); }"
    "QPushButton:disabled { color: #aca899; border-color: #c9c7ba; }"
    "QToolBar#transport { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #fbfaf6, stop:1 #e3e0d0); border-bottom: 1px solid #aca899; }"
    "QToolBar#transport QToolButton:hover { background: #fdf3d4; }"
    "QToolButton:checked, QToolBar#transport QToolButton:checked { background: #c1d2ee; color: #000000; border: 1px solid #316ac5; border-radius: 2px; }"
    "QComboBox, QLineEdit { background: #ffffff; color: #000000; border: 1px solid #7f9db9; border-radius: 0; padding: 1px 3px; }"
    "QComboBox:hover, QLineEdit:focus { border-color: #316ac5; }"
    "QSplitter::handle { background: #ece9d8; }"
    "QScrollBar:vertical, QScrollBar:horizontal { background: #f3f1ec; border: none; }"
    "QScrollBar::handle { background: #c3d3fd; border: 1px solid #8fa9e3; border-radius: 3px; min-height: 20px; min-width: 20px; }"
    "QScrollBar::handle:hover { background: #d6e2ff; }"
    "QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }"
    "QListWidget, QTreeView, QTreeWidget { background: #ffffff; color: #000000; border: 1px solid #7f9db9; }"
    "QListWidget::item:selected, QTreeView::item:selected { background: #316ac5; color: #ffffff; }"
    "QHeaderView::section { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ffffff, stop:1 #ebeadb); color: #000000; padding: 2px 4px;"
    " border: none; border-right: 1px solid #c7c5b2; border-bottom: 2px solid #d6d3c4; }";

// Platinum: late-90s light grey, rounded buttons with a black outline, a dark violet menu highlight and lavender for
// what's picked.
const char* const kPlatinumLook =
    "* { font-family: \"Charcoal\", \"Geneva\", \"Verdana\", \"DejaVu Sans\"; font-size: 8pt; }"
    "QMainWindow, QDialog { background: #dddddd; }"
    "QMenuBar { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #f4f4f4, stop:1 #d8d8d8); color: #000000; border-bottom: 1px solid #000000; }"
    "QMenuBar::item:selected { background: #333399; color: #ffffff; }"
    "QTabWidget::pane { border: 1px solid #666666; background: #e6e6e6; }"
    "QTabBar::tab { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #eeeeee, stop:1 #bbbbbb); color: #000000; padding: 3px 12px;"
    " margin-top: 2px; border: 1px solid #666666; border-bottom: none; border-top-left-radius: 5px; border-top-right-radius: 5px; }"
    "QTabBar::tab:selected { background: #e6e6e6; color: #000000; margin-top: 0; border-bottom: none; }"
    "QPushButton { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ffffff, stop:0.5 #e6e6e6, stop:1 #bbbbbb); color: #000000;"
    " border: 1px solid #000000; border-radius: 5px; padding: 3px 12px; }"
    "QPushButton:hover { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ffffff, stop:1 #ccccdd); }"
    "QPushButton:pressed, QPushButton:checked { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #777777, stop:1 #aaaaaa); color: #ffffff; }"
    "QPushButton:disabled { color: #999999; border-color: #999999; }"
    "QToolBar#transport { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #eeeeee, stop:1 #cccccc); border-top: 1px solid #ffffff;"
    " border-bottom: 1px solid #888888; }"
    "QToolBar#transport QToolButton:hover { background: #ccccdd; }"
    "QToolButton:checked, QToolBar#transport QToolButton:checked { background: #ccccff; color: #000000; border: 1px solid #333399; border-radius: 4px; }"
    "QComboBox, QLineEdit { background: #ffffff; color: #000000; border: 1px solid #666666; border-radius: 0; padding: 1px 3px; }"
    "QComboBox:hover, QLineEdit:focus { border: 1px solid #333399; }"
    "QSplitter::handle { background: #bbbbbb; }"
    "QScrollBar:vertical, QScrollBar:horizontal { background: #cccccc; border: 1px solid #888888; }"
    "QScrollBar::handle { background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #ddddff, stop:1 #9999cc); border: 1px solid #333366;"
    " min-height: 20px; min-width: 20px; }"
    "QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }"
    "QListWidget, QTreeView, QTreeWidget { background: #ffffff; color: #000000; border: 1px solid #666666; }"
    "QListWidget::item:selected, QTreeView::item:selected { background: #ccccff; color: #000000; }"
    "QHeaderView::section { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #f4f4f4, stop:1 #cccccc); color: #000000; padding: 2px 4px;"
    " border: none; border-right: 1px solid #888888; border-bottom: 1px solid #888888; }";

// Workbench: a late-80s home computer's desktop. Blue, white, black and orange, raised and sunken edges, a white menu
// bar with blue words.
const char* const kWorkbenchLook =
    "* { font-family: \"Topaz a600a1200a400\", \"Topaz\", \"Cascadia Code\", \"Consolas\", \"DejaVu Sans Mono\", monospace; font-size: 8.5pt; }"
    "QMainWindow, QDialog { background: #0055aa; }"
    "QMenuBar { background: #ffffff; color: #0055aa; border-bottom: 2px solid #000022; }"
    "QMenuBar::item:selected { background: #0055aa; color: #ffffff; }"
    "QTabWidget::pane { border: 1px solid #ffffff; background: #0055aa; }"
    "QTabBar::tab { background: #0055aa; color: #ffffff; padding: 3px 12px; margin-right: 2px; border-width: 1px; border-style: solid;"
    " border-color: #ffffff #000022 #0055aa #ffffff; }"
    "QTabBar::tab:selected { background: #ff8800; color: #000022; border-bottom: 0px solid #ff8800; }"
    "QPushButton { background: #0055aa; color: #ffffff; border-width: 2px; border-style: solid; border-color: #ffffff #000022 #000022 #ffffff;"
    " border-radius: 0; padding: 3px 12px; }"
    "QPushButton:pressed, QPushButton:checked { background: #ff8800; color: #000022; border-color: #000022 #ffffff #ffffff #000022; }"
    "QPushButton:disabled { color: #8aa8cc; }"
    "QToolBar#transport { background: #0055aa; border-top: 1px solid #ffffff; border-bottom: 1px solid #000022; }"
    "QToolBar#transport QToolButton:hover { background: #1a6ec4; }"
    "QToolButton:checked, QToolBar#transport QToolButton:checked { background: #ff8800; color: #000022; border-radius: 0; }"
    "QComboBox, QLineEdit { background: #0055aa; color: #ffffff; border-width: 2px; border-style: solid; border-color: #000022 #ffffff #ffffff #000022;"
    " border-radius: 0; padding: 1px 4px; }"
    "QSplitter::handle { background: #000022; }"
    "QScrollBar:vertical, QScrollBar:horizontal { background: #0055aa; border: 1px solid #ffffff; }"
    "QScrollBar::handle { background: #ffffff; border: 1px solid #000022; min-height: 20px; min-width: 20px; }"
    "QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }"
    "QListWidget, QTreeView, QTreeWidget { background: #0055aa; color: #ffffff; border: 1px solid #ffffff; }"
    "QListWidget::item:selected, QTreeView::item:selected { background: #ff8800; color: #000022; }"
    "QHeaderView::section { background: #0055aa; color: #ffffff; padding: 2px 4px; border-width: 1px; border-style: solid;"
    " border-color: #ffffff #000022 #000022 #ffffff; }";

// Workstation: a late-80s workstation's greys. A black menu bar, light grey panels with crisp raised edges, dark grey
// tabs and scroll bars, white for what's picked.
const char* const kWorkstationLook =
    "* { font-family: \"Helvetica\", \"Arial\", \"DejaVu Sans\"; font-size: 8pt; }"
    "QMainWindow, QDialog { background: #aaaaaa; }"
    "QMenuBar { background: #000000; color: #ffffff; }"
    "QMenuBar::item:selected { background: #ffffff; color: #000000; }"
    "QTabWidget::pane { border-width: 1px; border-style: solid; border-color: #ffffff #000000 #000000 #ffffff; background: #aaaaaa; }"
    "QTabBar::tab { background: #555555; color: #dddddd; padding: 3px 12px; margin-right: 1px; border-width: 1px 1px 0 1px; border-style: solid;"
    " border-color: #888888 #000000 #555555 #888888; }"
    "QTabBar::tab:selected { background: #aaaaaa; color: #000000; border-color: #ffffff #000000 #aaaaaa #ffffff; border-bottom: 0px solid #aaaaaa; }"
    "QPushButton { background: #aaaaaa; color: #000000; border-width: 1px 2px 2px 1px; border-style: solid; border-color: #ffffff #000000 #000000 #ffffff;"
    " border-radius: 0; padding: 3px 12px; }"
    "QPushButton:pressed, QPushButton:checked { background: #ffffff; border-color: #000000 #ffffff #ffffff #000000; }"
    "QPushButton:disabled { color: #666666; }"
    "QToolBar#transport { background: #aaaaaa; border-top: 1px solid #ffffff; border-bottom: 1px solid #555555; }"
    "QToolBar#transport QToolButton:hover { background: #c8c8c8; }"
    "QToolButton:checked, QToolBar#transport QToolButton:checked { background: #ffffff; color: #000000; border-width: 1px; border-style: solid;"
    " border-color: #555555 #ffffff #ffffff #555555; border-radius: 0; }"
    "QComboBox, QLineEdit { background: #ffffff; color: #000000; border-width: 1px; border-style: solid; border-color: #555555 #ffffff #ffffff #555555;"
    " border-radius: 0; padding: 1px 4px; }"
    "QSplitter::handle { background: #555555; }"
    "QScrollBar:vertical, QScrollBar:horizontal { background: #555555; border: none; }"
    "QScrollBar::handle { background: #aaaaaa; border-width: 1px; border-style: solid; border-color: #ffffff #000000 #000000 #ffffff;"
    " min-height: 20px; min-width: 20px; }"
    "QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }"
    "QListWidget, QTreeView, QTreeWidget { background: #ffffff; color: #000000; border: 1px solid #000000; }"
    "QListWidget::item:selected, QTreeView::item:selected { background: #aaaaaa; color: #000000; }"
    "QHeaderView::section { background: #aaaaaa; color: #000000; padding: 2px 4px; border-width: 1px; border-style: solid;"
    " border-color: #ffffff #555555 #555555 #ffffff; }";

// Tracker: a late-90s desktop's soft greys, with a yellow tab on whatever is open or on.
const char* const kTrackerLook =
    "* { font-family: \"Swis721 BT\", \"Verdana\", \"DejaVu Sans\"; font-size: 8pt; }"
    "QMainWindow, QDialog { background: #d8d8d8; }"
    "QMenuBar { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #f0f0f0, stop:1 #d8d8d8); color: #000000; border-bottom: 1px solid #989898; }"
    "QMenuBar::item:selected { background: #a8a8a8; color: #000000; }"
    "QTabWidget::pane { border: 1px solid #989898; background: #d8d8d8; }"
    "QTabBar::tab { background: #c8c8c8; color: #303030; padding: 3px 12px; margin-right: 1px; margin-top: 2px; border: 1px solid #989898;"
    " border-bottom: none; }"
    "QTabBar::tab:selected { background: #ffcb00; color: #000000; margin-top: 0; border-color: #b08c00; border-bottom: none; }"
    "QPushButton { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ffffff, stop:1 #d0d0d0); color: #000000; border: 1px solid #707070;"
    " border-radius: 3px; padding: 3px 12px; }"
    "QPushButton:hover { border-color: #3b6ec8; }"
    "QPushButton:pressed, QPushButton:checked { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #a8a8a8, stop:1 #c8c8c8); }"
    "QPushButton:disabled { color: #989898; border-color: #b0b0b0; }"
    "QToolBar#transport { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ececec, stop:1 #d0d0d0); border-bottom: 1px solid #989898; }"
    "QToolBar#transport QToolButton:hover { background: #e8e8e8; }"
    "QToolButton:checked, QToolBar#transport QToolButton:checked { background: #ffcb00; color: #000000; border: 1px solid #b08c00; border-radius: 2px; }"
    "QComboBox, QLineEdit { background: #ffffff; color: #000000; border: 1px solid #989898; border-radius: 0; padding: 1px 4px; }"
    "QComboBox:hover, QLineEdit:focus { border: 1px solid #3b6ec8; }"
    "QSplitter::handle { background: #b8b8b8; }"
    "QScrollBar:vertical, QScrollBar:horizontal { background: #c0c0c0; border: 1px solid #989898; }"
    "QScrollBar::handle { background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #f0f0f0, stop:1 #c8c8c8); border: 1px solid #707070;"
    " min-height: 20px; min-width: 20px; }"
    "QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }"
    "QListWidget, QTreeView, QTreeWidget { background: #ffffff; color: #000000; border: 1px solid #989898; }"
    "QListWidget::item:selected, QTreeView::item:selected { background: #c8c8c8; color: #000000; }"
    "QHeaderView::section { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #f0f0f0, stop:1 #d0d0d0); color: #000000; padding: 2px 4px;"
    " border: none; border-right: 1px solid #a8a8a8; border-bottom: 1px solid #989898; }";

// The theme's own look, or nothing for the themes made from colours alone.
QString look(const QString& id)
{
    if (id == QLatin1String("terminal"))
        return mono({kMonoFont, "#020403", "#33ff66", "#001a08", "#1f7a3a", "#12301c", "#ffb000", "#1a0f00", "#b8ffcf", "#000000", "#1f5030", "1px solid"});
    if (id == QLatin1String("amber"))
        return mono({kMonoFont, "#040300", "#ffb000", "#1a0f00", "#8a5c00", "#3a2600", "#fff4d6", "#1a0f00", "#ffcc66", "#000000", "#6a4a10", "1px solid"});
    if (id == QLatin1String("dosblue")) // a grey menu bar and menus, cyan double-line boxes, like a text-mode program
        return mono({"\"Lucida Console\", \"Consolas\", \"DejaVu Sans Mono\", monospace", "#0000aa", "#55ffff", "#000000", "#00aaaa", "#2a2ad0",
                     "#ffff55", "#000000", "#ffffff", "#000077", "#6a6ac0", "3px double"})
            + QStringLiteral("QMenuBar { background: #aaaaaa; color: #000000; border-bottom: none; }"
                             "QMenuBar::item:selected { background: #000000; color: #aaaaaa; }")
            + menu("#aaaaaa", "#000000", "border: 3px double #000000", "#000000", "#aaaaaa", "#000000", "#555555", "#0000aa");
    if (id == QLatin1String("teletext")) // blue bands, and yellow for what's on
        return mono({kMonoFont, "#000000", "#00ffff", "#000000", "#2a2aff", "#0000aa", "#ffff00", "#000000", "#ffffff", "#000000", "#4a4acc", "1px solid"})
            + QStringLiteral("QMenuBar { background: #0000ff; color: #ffff00; border-bottom: none; }"
                             "QMenuBar::item:selected { background: #ffff00; color: #0000ff; }"
                             "QTabBar::tab:selected { background: #ffff00; color: #000000; border-color: #ffff00; }")
            + menu("#000000", "#ffffff", "border: 1px solid #0000ff", "#ffff00", "#000000", "#0000ff", "#4a4acc", "#ffff00");
    if (id == QLatin1String("plasma")) // an orange gas-plasma screen
        return mono({kMonoFont, "#0a0200", "#ff5a1a", "#1a0500", "#8a2a08", "#3a1000", "#ffd0a0", "#1a0500", "#ffa070", "#000000", "#6a2a10", "1px solid"});
    if (id == QLatin1String("homemicro")) // a home computer's blue-violet screen in its lighter border colour
        return mono({kMonoFont, "#40318d", "#a59ff0", "#20185a", "#7869c4", "#5546a8", "#e6e66a", "#20185a", "#d8d4ff", "#2e2370", "#7a70b8", "1px solid"});
    if (id == QLatin1String("pocketlcd")) // four greens of a handheld's LCD
        return mono({kMonoFont, "#9bbc0f", "#0f380f", "#9bbc0f", "#306230", "#8bac0f", "#306230", "#9bbc0f", "#0f380f", "#a8c42a", "#5a7a30", "2px solid"});
    if (id == QLatin1String("lineprinter")) // green-bar printer paper
        return mono({kMonoFont, "#f6f4ea", "#1a1a1a", "#f6f4ea", "#9ab89a", "#dcebd8", "#2a6a3a", "#ffffff", "#1a1a1a", "#ffffff", "#9a9a90", "1px dashed"});
    if (id == QLatin1String("vector")) // white vector lines on black, magenta for what's on
        return mono({kMonoFont, "#000000", "#e8f4ff", "#000000", "#3a5a7a", "#0c1a2a", "#ff3df0", "#000000", "#c8dcff", "#000000", "#4a5a6a", "1px solid"});
    if (id == QLatin1String("ninetyfive"))
        return QString::fromLatin1(kNinetyFiveLook)
            + menu("#c0c0c0", "#000000", "border-width: 2px; border-style: solid; border-color: #dfdfdf #404040 #404040 #dfdfdf", "#000080", "#ffffff",
                   "#808080", "#808080", "#000080")
            + spin("#ffffff", "#000000", kSunken95, "#c0c0c0", "border-width: 1px; border-style: solid; border-color: #ffffff #404040 #404040 #ffffff",
                   "#000000", "#d4d4d4");
    if (id == QLatin1String("luna"))
        return QString::fromLatin1(kLunaLook) + menu("#ffffff", "#000000", "border: 1px solid #aca899", "#316ac5", "#ffffff", "#aca899", "#aca899", "#316ac5")
            + spin("#ffffff", "#000000", "border: 1px solid #7f9db9", "#c3d3fd", "border: 1px solid #ffffff", "#4d6185", "#d6e2ff");
    if (id == QLatin1String("platinum"))
        return QString::fromLatin1(kPlatinumLook) + menu("#eeeeee", "#000000", "border: 1px solid #000000", "#333399", "#ffffff", "#999999", "#999999", "#333399")
            + spin("#ffffff", "#000000", "border: 1px solid #666666", "#dddddd", "border: none; border-left: 1px solid #666666", "#000000", "#ccccdd");
    if (id == QLatin1String("workbench"))
        return QString::fromLatin1(kWorkbenchLook) + menu("#ffffff", "#0055aa", "border: 2px solid #000022", "#0055aa", "#ffffff", "#0055aa", "#8aa8cc", "#000022")
            + spin("#0055aa", "#ffffff", "border-width: 2px; border-style: solid; border-color: #000022 #ffffff #ffffff #000022", "#0055aa",
                   "border-width: 1px; border-style: solid; border-color: #ffffff #000022 #000022 #ffffff", "#ffffff", "#1a6ec4");
    if (id == QLatin1String("workstation"))
        return QString::fromLatin1(kWorkstationLook)
            + menu("#aaaaaa", "#000000", "border-width: 1px; border-style: solid; border-color: #ffffff #000000 #000000 #ffffff", "#ffffff", "#000000",
                   "#555555", "#666666", "#000000")
            + spin("#ffffff", "#000000", "border-width: 1px; border-style: solid; border-color: #555555 #ffffff #ffffff #555555", "#aaaaaa",
                   "border-width: 1px; border-style: solid; border-color: #ffffff #000000 #000000 #ffffff", "#000000", "#c8c8c8");
    if (id == QLatin1String("tracker"))
        return QString::fromLatin1(kTrackerLook) + menu("#dedede", "#000000", "border: 1px solid #989898", "#a8a8a8", "#000000", "#a8a8a8", "#989898", "#3b6ec8")
            + spin("#ffffff", "#000000", "border: 1px solid #989898", "#e8e8e8", "border: none; border-left: 1px solid #989898", "#303030", "#ffffff");
    return {};
}

void apply(QApplication& app, const QString& id)
{
    QSettings settings;
    if (!id.isEmpty())
        settings.setValue(QStringLiteral("ui/theme"), id);
    const QString want = id.isEmpty() ? settings.value(QStringLiteral("ui/theme"), QStringLiteral("synthwave")).toString() : id;
    g_current = 0;
    for (size_t i = 0; i < kThemes.size(); ++i)
        if (want == QLatin1String(kThemes[i].id))
            g_current = i;
    const Colors& t = c();

    static bool styled = false; // (once: a new style polishes every widget again)
    if (!styled)
        app.setStyle(new Style(QStyleFactory::create(QStringLiteral("Fusion"))));
    styled = true;
    // The type: a retro look's own (its "* { font-family; font-size }" rule, taken out of the style sheet and set as the
    // application's font: far quicker than a style sheet font on every widget), then Text Size: small, normal or large.
    static const QFont standard = app.font(); // (the system's, before any theme)
    static const QRegularExpression fontRule(QStringLiteral(R"(\* \{ font-family: ([^;]+); font-size: ([\d.]+)pt; \})"));
    QString own = look(want);
    QFont font = standard;
    if (const auto m = fontRule.match(own); m.hasMatch()) {
        QStringList families;
        for (const QString& f : m.captured(1).split(QLatin1Char(',')))
            families << f.trimmed().remove(QLatin1Char('"'));
        font.setFamilies(families);
        if (families.contains(QLatin1String("monospace")))
            font.setStyleHint(QFont::Monospace);
        font.setPointSizeF(m.captured(2).toDouble());
        own.remove(m.capturedStart(), m.capturedLength());
    }
    const QString size = settings.value(QStringLiteral("ui/textSize")).toString();
    if (size == QLatin1String("small"))
        font.setPointSizeF(8);
    else if (size == QLatin1String("normal"))
        font.setPointSizeF(standard.pointSizeF());
    else if (size == QLatin1String("large"))
        font.setPointSizeF(10.5);
    if (!(font == app.font()))
        app.setFont(font);
    QPalette p;
    p.setColor(QPalette::Window, t.window);
    p.setColor(QPalette::WindowText, t.text);
    p.setColor(QPalette::Base, t.base);
    p.setColor(QPalette::AlternateBase, t.panel);
    // Tooltips: black on pale yellow in every theme, the style Windows draws them in anyway.
    p.setColor(QPalette::ToolTipBase, QColor(0xff, 0xff, 0xe1));
    p.setColor(QPalette::ToolTipText, Qt::black);
    p.setColor(QPalette::Text, t.text);
    p.setColor(QPalette::Button, t.raised);
    p.setColor(QPalette::ButtonText, t.text);
    p.setColor(QPalette::BrightText, t.bright);
    p.setColor(QPalette::Highlight, t.accent);
    p.setColor(QPalette::HighlightedText, t.onAccent);
    p.setColor(QPalette::Link, t.accent);
    p.setColor(QPalette::PlaceholderText, t.faint);
    p.setColor(QPalette::Light, t.hover);
    p.setColor(QPalette::Midlight, t.raised);
    p.setColor(QPalette::Mid, t.line);
    p.setColor(QPalette::Dark, t.deep);
    p.setColor(QPalette::Shadow, t.deep);
    for (auto role : {QPalette::Text, QPalette::ButtonText, QPalette::WindowText})
        p.setColor(QPalette::Disabled, role, t.faint);
    app.setPalette(p);
    // Qt repolishes a changed application style sheet widget by widget and again under each ancestor (widgets x depth:
    // over a minute with a long effect chain in a debug build). Taken away and set new, it polishes each widget once.
    app.setStyleSheet(QString());
    app.setStyleSheet(css(QStringLiteral(
        "QToolTip { color: #000000; background-color: #ffffe1; border: 1px solid #767676; padding: 3px; }"
        "QSplitter::handle { background: @deep; }"
        "QLabel#menuHeading { color: @dim; }"
        "QToolBar { border: none; spacing: 2px; padding: 2px; }"
        "QToolButton { padding: 3px 6px; }"
        "QToolButton:checked { background: @checked; border-radius: 2px; }"
        "QToolBar#transport QToolButton { padding: 3px 5px; border-radius: 3px; }"
        "QToolBar#transport QToolButton:hover { background: @hover; }"
        "QTabWidget::pane { border: 1px solid @deep; }"
        "QTabBar::tab { background: @panel; color: @dim; padding: 4px 12px; border: 1px solid @deep; }"
        "QTabBar::tab:selected { background: @raised; color: @bright; border-bottom: 2px solid @accent; }")
        + own));
    // Widget style sheets made from the theme.
    for (QWidget* w : QApplication::allWidgets())
        if (const QVariant sheet = w->property(kSheetProperty); sheet.isValid())
            w->setStyleSheet(css(sheet.toString()));
    for (QWidget* w : QApplication::topLevelWidgets())
        for (QAction* a : w->findChildren<QAction*>())
            if (const QVariant icon = a->property(kIconProperty); icon.isValid())
                a->setIcon(transportIcon(Icon(icon.toInt())));
}

namespace {

void drawIcon(QPainter& p, Icon icon, const QColor& c, double s)
{
    // Drawn on a 24x24 grid, scaled by s.
    p.scale(s, s);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    auto tri = [&](double x0, double x1, double y0 = 5, double y1 = 19) { // pointing from x0 to x1
        QPainterPath path;
        path.moveTo(x0, y0);
        path.lineTo(x1, (y0 + y1) / 2);
        path.lineTo(x0, y1);
        path.closeSubpath();
        p.drawPath(path);
    };
    auto bar = [&](double x, double w = 2.6) { p.drawRect(QRectF(x, 5, w, 14)); };
    switch (icon) {
    case Icon::Play: tri(7, 19); break;
    case Icon::PlayFromStart: bar(4); tri(9, 20); break;
    case Icon::Pause: bar(7, 3.5); bar(13.5, 3.5); break;
    case Icon::Stop: p.drawRect(QRectF(6.5, 6.5, 11, 11)); break;
    case Icon::GoToStart: bar(3.5); tri(13, 6.5); tri(20.5, 14); break;
    case Icon::GoToEnd: tri(3.5, 10); tri(11, 17.5); bar(17.9); break;
    case Icon::PrevFrame: bar(6); tri(18, 9.5); break;
    case Icon::NextFrame: tri(6, 14.5); bar(15.4); break;
    case Icon::Loop: {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(c, 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(4.5, 5.5, 15, 13), 30 * 16, 300 * 16);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        QPainterPath head;
        head.moveTo(15.5, 3.5);
        head.lineTo(21, 7.5);
        head.lineTo(15, 10.5);
        head.closeSubpath();
        p.drawPath(head);
        break;
    }
    }
}

QPixmap iconPixmap(Icon icon, const QColor& c)
{
    QPixmap pm(48, 48);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    drawIcon(p, icon, c, 2.0);
    return pm;
}

} // namespace

QIcon transportIcon(Icon icon)
{
    const Colors& t = c();
    QIcon ic;
    ic.addPixmap(iconPixmap(icon, icon == Icon::Play ? t.good : t.text), QIcon::Normal, QIcon::Off);
    ic.addPixmap(iconPixmap(icon, t.bright), QIcon::Active, QIcon::Off);
    ic.addPixmap(iconPixmap(icon, t.faint), QIcon::Disabled, QIcon::Off);
    ic.addPixmap(iconPixmap(icon, t.key), QIcon::Normal, QIcon::On); // checked (loop)
    ic.addPixmap(iconPixmap(icon, t.dark ? t.key.lighter(120) : t.key.darker(120)), QIcon::Active, QIcon::On);
    return ic;
}

void setIcon(QAction* a, Icon icon)
{
    a->setProperty(kIconProperty, int(icon));
    a->setIcon(transportIcon(icon));
}

} // namespace theme
