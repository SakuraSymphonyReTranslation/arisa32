#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace dc4scene::forest {

// CIRCUS.exe /2 updates the field every 10 ms. Object indices follow placement order.
constexpr int kTicks = 3000;
constexpr int kTickMs = 10;
constexpr int kCells = 12;
constexpr int kTile = 128;
constexpr int kLeft = 144, kTop = 152;
enum Kind { FlatTree, RoundTree, LowGrass, TallGrass, River, Lake, KindCount };
constexpr int kPoints[] = {10, 15, 15, 10, 20, 30, 100, 50, -20, -10};
constexpr int kFood[] = {11, 3, 3, 4, 5, 6, 7, 12, 9, 10};

struct Rule {
    int top, height;
    int duration, extra, cooldown;
    int check_from, window;
    int first, second, item_a, item_b, item_c;
};

// Hit boxes, harvest times, click history and Miharu's item rolls (0x45c1cc..0x45c33f).
constexpr Rule kRules[] = {
    { 0, 114, 200, 100, 350, 50, 50, 90,  5, 0, 7, 8},
    { 0, 114, 100, 200, 250, 60, 60, 85,  5, 1, 7, 8},
    {60,  64, 300,   1, 250, 60, 60, 90,  5, 2, 7, 8},
    {16, 100, 200,   1, 350, 50, 40, 85,  5, 3, 7, 8},
    {20,  96, 200, 100, 500, 60, 60, 30, 60, 9, 4, 5},
    {32,  88, 300,   1, 500, 40, 40, 15,  5, 5, 6, 9},
};

struct Spot {
    Kind kind = FlatTree;
    int cell = 0, x = 0, y = 0;
    int active = 0, cooldown = 0, age = 0;
    int shake = 0, recovery = 0;
    std::array<int, 5> recent{};

    int depth() const { return kind >= River ? 100 : y + kRules[kind].top + kRules[kind].height; }
    bool contains(int px, int py) const {
        const int top = y + kRules[kind].top;
        return px >= x && px < x + kTile && py >= top && py < top + kRules[kind].height;
    }
    bool too_fast() {
        // The PC records one bit per tick and checks for five distinct ticks in the window.
        if (recent.back() != age) {
            std::rotate(recent.begin(), recent.begin() + 1, recent.end());
            recent.back() = age;
        }
        const Rule& r = kRules[kind];
        return age >= r.check_from && recent.front() > age - r.window;
    }
    void deplete() {
        cooldown = kRules[kind].cooldown;
        active = shake = recovery = 0;
    }
    void tick(bool walking) {
        if (shake > 0) --shake;
        if (recovery > 0) --recovery;
        if (!walking && cooldown > 0 && --cooldown == 0) recovery = 6;
        if (active > 0 && --active == 0) deplete();
        if (active > 0) ++age;
    }
    int frame() const {
        if (cooldown) return 6;
        if (recovery) return 3 + (6 - recovery) / 2;
        if (kind >= River || shake == 0 || shake > 10) return 0;
        return shake > 5 ? 1 : 2;
    }
};

struct Actor {
    int fx = 0, fy = 0, current = -1, target = -1;
    int vx = 0, vy = 0, direction = 0, steps = 0, gather = 0;
    int x() const { return fx / 1000; }
    int y() const { return fy / 1000; }
    bool walking() const { return target >= 0; }
    int frame() const {
        if (!walking()) return gather > 0 ? 15 : 0;
        const int pose = steps / 10;
        return 5 * direction + (pose == 0 ? 0 : 1 + (pose - 1) % 4);
    }
    void move(int id, const Spot& dest) {
        target = id;
        steps = gather = 0;
        const int dx = dest.x - x(), dy = dest.y - y();
        const int length = std::max(1, int(std::sqrt(double(dx * dx + dy * dy)) * 1000));
        vx = dx * 4000000 / length;
        vy = dy * 4000000 / length;
        direction = std::abs(dx) > std::abs(dy) ? (dx < 0 ? 1 : 2) : (dy < 0 ? 3 : 0);
    }
    bool advance(const Spot& dest) {
        fx += vx;
        fy += vy;
        ++steps;
        if (std::abs(x() - dest.x) >= 8 || std::abs(y() - dest.y) >= 8) return false;
        fx = dest.x * 1000;
        fy = dest.y * 1000;
        current = target;
        target = -1;
        return true;
    }
};

struct Pickup {
    int x, y, item;
    bool rival;
    int age = 0;
};

struct Round {
    std::array<Spot, kCells> spots{};
    std::array<int, kCells> cells{};
    int count = 0;
    Actor player{272000, 290000}, miharu{400000, 290000, 4};
    int score = 0, rival_score = 0;
    int ticks = 0, last_click = -1, rival_duration = 0, rival_wait = 0;
    int jam = 0, jam_x = 0, jam_y = 0;
    std::vector<Pickup> pickups;
    std::mt19937 random;

    int roll(int limit) { return int(random() % (limit + 1)); }
    int free_cell() {
        int cell = roll(kCells) % kCells;
        while (cells[cell] != -1) cell = (cell + 1) % kCells;
        return cell;
    }
    void place(int cell, Kind kind) {
        cells[cell] = count;
        Spot& s = spots[count++];
        s.kind = kind;
        s.cell = cell;
        s.x = kLeft + cell % 4 * kTile + (kind == River ? 0 : roll(4));
        s.y = kTop + cell / 4 * kTile + (kind == River ? 0 : roll(4));
    }
    explicit Round(uint32_t seed) : random(seed) {
        cells.fill(-1);
        if (roll(100) < 30) {
            place(free_cell(), Lake);
        } else if (roll(100) < 50) {
            const int start = ((roll(2) + 1) % 3) * 4;
            for (int i = 0; i < 4; ++i) place(start + i, River);
        }
        for (int i = 0; i < 8; ++i) {
            const int cell = free_cell();
            place(cell, Kind((i < 4 ? FlatTree : LowGrass) + roll(1)));
        }
    }
    int hit(int x, int y) const {
        int found = -1;
        for (int i = 0; i < count; ++i) {
            if (!spots[i].contains(x, y)) continue;
            if (found < 0 || spots[i].depth() > spots[found].depth()) found = i;
        }
        return found;
    }
    int duration(Kind k) { return kRules[k].duration + roll(kRules[k].extra); }
    int player_item(Spot& s) {
        if (s.too_fast()) return s.kind < River ? 8 : 9;
        switch (s.kind) {
        case FlatTree: case RoundTree: return roll(14) == 0 ? 7 : int(s.kind);
        case LowGrass: case TallGrass:
            if (roll(s.kind == LowGrass ? 9 : 14) == 0) return 8;
            return roll(19) == 0 ? 7 : int(s.kind);
        case River:
            if (roll(4) == 0) return 9;
            return roll(19) == 0 ? 5 : 4;
        case Lake:
            if (roll(20) == 0) return 5;
            return roll(10) == 0 ? 4 : 9;
        default: return 0;
        }
    }
    void collect(Spot& s, int item, bool rival) {
        s.shake = 12;
        s.recovery = 0;
        pickups.push_back({s.x + 32, s.y - 16, item, rival});
        (rival ? rival_score : score) += kPoints[item];
        (rival ? miharu : player).gather = 100;
    }
    void click(int id) {
        if (id < 0 || id >= count || player.walking() || ticks >= kTicks || ticks == last_click) return;
        last_click = ticks;
        Spot& s = spots[id];
        if (id != player.current) return player.move(id, s);
        if (s.cooldown > 0 && !s.active) return;
        if (!s.active) {
            s.age = 0;
            s.recent.fill(-1);
            s.active = duration(s.kind);
        }
        collect(s, player_item(s), false);
    }
    int destination() {
        if (roll(9) == 0) return player.walking() ? player.target : player.current;
        // The lookup at 0x465a78 is indexed by the rival's object number, then by distance.
        const int origin = miharu.current;
        for (int distance = 1; distance <= 5; ++distance) {
            int ring[kCells];
            int n = 0;
            for (int cell = 0; cell < kCells; ++cell) {
                const int d = std::abs(cell % 4 - origin % 4) + std::abs(cell / 4 - origin / 4);
                if (d == distance) ring[n++] = cell;
            }
            if (!n) break;
            const int start = roll(n);
            for (int i = 0; i < n; ++i) {
                const int id = cells[ring[(start + i) % n]];
                if (id >= 0 && spots[id].cooldown == 0) return id;
            }
        }
        return -1;
    }
    void update_rival() {
        if (miharu.walking()) {
            Spot& s = spots[miharu.target];
            if (!miharu.advance(s)) return;
            if (!player.walking() && player.current == miharu.current) {
                jam = 30;
                jam_x = s.x;
                jam_y = s.y - 16;
                s.active = 50;
                return;
            }
            rival_duration = duration(s.kind);
            return;
        }
        if (rival_wait > 0) {
            --rival_wait;
            return;
        }
        if (rival_duration <= 0) {
            const int id = destination();
            if (id >= 0 && id != miharu.current) miharu.move(id, spots[id]);
            return;
        }
        Spot& s = spots[miharu.current];
        rival_duration -= 25;
        if (rival_duration <= 0) return s.deplete();
        const Rule& r = kRules[s.kind];
        const int draw = roll(100);
        const int item = draw < r.first ? r.item_a : draw < r.first + r.second ? r.item_b : r.item_c;
        collect(s, item, true);
        rival_wait = 26;
    }
    void tick() {
        if (ticks >= kTicks) return;
        ++ticks;
        if (jam > 0) --jam;
        if (player.gather > 0) --player.gather;
        if (miharu.gather > 0) --miharu.gather;
        for (auto& p : pickups) ++p.age;
        pickups.erase(std::remove_if(pickups.begin(), pickups.end(), [](const Pickup& p) {
            return p.age >= 30;
        }), pickups.end());
        for (int i = 0; i < count; ++i) spots[i].tick(player.walking());
        if (player.walking()) player.advance(spots[player.target]);
        update_rival();
    }
};

} // namespace dc4scene::forest
