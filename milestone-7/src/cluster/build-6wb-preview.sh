#!/bin/sh
set -eu

if [ "${1:-}" = "--help" ] || [ "${1:-}" = "-h" ]; then
    printf 'Usage: %s [output.html]\n' "$0"
    exit 0
fi

if [ "$#" -gt 1 ]; then
    printf 'Usage: %s [output.html]\n' "$0" >&2
    exit 2
fi

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
artwork_dir="$script_dir/grafite_oro"
output=${1:-6wb-preview.html}
build_dir=$(mktemp -d "${TMPDIR:-/tmp}/6wb-preview.XXXXXX")
trap 'rm -rf -- "$build_dir"' EXIT
trap 'exit 1' HUP INT TERM

cat > "$build_dir/preview.cpp" <<'CPP'
#include "artwork6wb.hpp"
#include <iostream>
#include <string>

using namespace nbt::sixwbkit;

void svg(const Scene& scene, unsigned width, unsigned height, const char* label) {
    std::cout << "<svg viewBox=\"0 0 " << width << " " << height
              << "\" role=\"img\" aria-label=\"" << label << "\">\n";
    for (Scene::const_iterator shape = scene.begin(); shape != scene.end(); ++shape) {
        std::cout << "<path fill=\"" << rgb(shape->fill) << "\" stroke=\"" << rgb(shape->stroke)
                  << "\" stroke-width=\"" << shape->strokeWidth
                  << "\" stroke-linecap=\"round\" stroke-linejoin=\"round\" fill-rule=\"evenodd\" d=\"";
        for (size_t c = 0; c < shape->contours.size(); ++c) {
            const Contour& contour = shape->contours[c];
            for (size_t p = 0; p < contour.points.size(); ++p) {
                std::cout << (p == 0 ? "M " : "L ") << contour.points[p].x << " " << contour.points[p].y << " ";
            }
            if (contour.closed && !contour.points.empty()) std::cout << "Z ";
        }
        std::cout << "\"/>\n";
    }
    std::cout << "</svg>\n";
}

void card(const NavigationEvent& event, const char* title) {
    std::cout << "<article><h3>" << title << "</h3><div class=\"main\">";
    svg(renderManeuver(event, Rect(0, 0, 220, 157)), 221, 158, "Большой манёвр");
    std::cout << "</div><div class=\"mini\"><span>Миниатюра</span>";
    svg(renderMiniature(event, Rect(0, 0, 31, 31)), 32, 32, "Белая миниатюра");
    std::cout << "</div></article>\n";
}

int main() {
    std::cout << "<!doctype html><html lang=\"ru\"><meta charset=\"utf-8\">"
                 "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
                 "<title>Графика BMW 6WB</title><style>"
                 "body{margin:2rem auto;padding:0 1rem;max-width:78rem;background:#101114;color:#f2f3f5;"
                 "font:16px system-ui,sans-serif}h1,h2{margin-bottom:.5rem}"
                 "p,span{color:#b9bdc5}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(225px,1fr));gap:12px}"
                 "article{min-width:0;padding:12px;background:#1c1e23;border:1px solid #343741;border-radius:8px}"
                 "h3{font-size:14px;overflow-wrap:anywhere;margin:0 0 10px}"
                 "svg{display:block;width:100%;height:auto;background:#090a0d;border-radius:4px}"
                 ".mini{display:flex;align-items:center;justify-content:space-between;gap:10px;margin-top:10px;font-size:13px}"
                 ".mini svg{width:40px}.lanes{max-width:460px}</style>"
                 "<h1>Графика BMW 6WB</h1><p>Геометрия из текущего artwork6wb.cpp. Цвета взяты из rgb() для экрана браузера.</p>"
                 "<h2>Полосы</h2><p>На средней полосе Android Auto подсветил направление направо.</p><div class=\"lanes\">";
    std::vector<Lane> lanes(3);
    lanes[0].directions.push_back(Direction(4));
    lanes[1].directions.push_back(Direction(1));
    lanes[1].directions.push_back(Direction(5, true));
    lanes[2].directions.push_back(Direction(5));
    svg(renderLanes(lanes, Rect(0, 0, 282, 39)), 283, 40, "Три полосы, средняя выделена");
    std::cout << "</div><h2>Манёвры</h2><div class=\"grid\">\n";
    NavigationEvent event;
    event.maneuver = Maneuver::RoundaboutCW;
    event.hasExitAngle = true;
    event.exitAngle = 210;
    event.hasExitNumber = true;
    event.exitNumber = 3;
    card(event, "RoundaboutCW · 210° · съезд 3");
    for (int i = Maneuver::Start; i < Maneuver::Count; ++i) {
        event = NavigationEvent();
        event.maneuver = static_cast<Maneuver::Value>(i);
        card(event, describe(event.maneuver).key);
    }
    std::cout << "</div><h2>Номера съездов</h2><div class=\"grid\">\n";
    event = NavigationEvent();
    event.maneuver = Maneuver::RoundaboutCW;
    event.hasExitNumber = true;
    for (unsigned exit = 1; exit <= 10; ++exit) {
        event.exitNumber = exit;
        const std::string title = "Съезд " + std::to_string(exit);
        card(event, title.c_str());
    }
    std::cout << "</div></html>\n";
}
CPP

"${CXX:-c++}" -std=c++11 -I "$artwork_dir" \
    "$build_dir/preview.cpp" "$artwork_dir/artwork6wb.cpp" \
    -o "$build_dir/preview"
"$build_dir/preview" > "$build_dir/6wb-preview.html"
cat "$build_dir/6wb-preview.html" > "$output"
printf '%s\n' "$output"
