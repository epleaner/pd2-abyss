// Server game-thread state. Events with immediate exits defer to the next
// kill-gated destination just like Markets and Sanctuaries.
bool BaneCombat(Pending::ZoneKind kind) {
    return kind == Pending::ZoneKind::Monster || BossZone(kind);
}
int BaneFirstDepth(int source, int depth) {
    if (source <= 1 || source == 20) return depth;
    const auto& previous = zoneSlots[source];
    return RoguelikeBanes::FirstDepth(depth, previous.absoluteDepth,
        BaneCombat(previous.kind), previous.banes.firstDepth);
}
unsigned BaneCount(int depth) {
    return RoguelikeBanes::Count(banePool, BaneFirstDepth(runStage.load(), depth), depth);
}
void BeginBaneVisit(int source, int level, const BaneSelection* saved = nullptr, bool cleared = false) {
    ClearBaneLabels();
    auto& slot = zoneSlots[level];
    const int depth = level == 20 ? 1 : slot.absoluteDepth;
    const int first = saved && saved->firstDepth ? saved->firstDepth : BaneFirstDepth(source, depth);
    slot.banes = {};
    slot.baneIds = {};
    slot.baneClasses = {};
    slot.baneError.clear();
    slot.banes.firstDepth = first;
    if (cleared || (level != 20 && !BaneCombat(slot.kind))) return;
    if (saved && saved->firstDepth) {
        // History is append-only. A moved save can lack the original history;
        // never substitute another memory for an already paid or missing one.
        if (saved->generation != baneGeneration) return;
        slot.banes = *saved;
        for (unsigned i = 0; i < slot.banes.count; ++i) {
            auto& index = slot.banes.indices[i];
            if (index >= banePool.size() || banePool[index].depth < first || banePool[index].depth > depth)
                index = SIZE_MAX;
        }
        return;
    }
    static thread_local std::minstd_rand random(GetTickCount() ^ GetCurrentThreadId());
    slot.banes = RoguelikeBanes::Draw(banePool, first, depth, random);
}
void SaveBaneVisit(json& snapshot, const BaneSelection& visit) {
    if (!visit.firstDepth) return;
    snapshot["bane_first_depth"] = visit.firstDepth;
    if (!baneGeneration.empty()) snapshot["bane_generation"] = baneGeneration;
    auto& ids = snapshot["bane_visits"] = json::array();
    for (unsigned i = 0; i < visit.count; ++i)
        if (visit.indices[i] != SIZE_MAX) ids.push_back(visit.indices[i]);
}
bool ReadBaneVisit(const json& snapshot, int depth, BaneSelection& visit) {
    const auto first = snapshot.find("bane_first_depth"), ids = snapshot.find("bane_visits");
    if (first == snapshot.end() && ids == snapshot.end()) return true;
    if (first == snapshot.end() || !first->is_number_integer() || *first < 1 || *first > depth ||
        ids == snapshot.end() || !ids->is_array() || ids->size() > visit.indices.size()) return false;
    visit.firstDepth = first->get<int>();
    if (snapshot.contains("bane_generation")) {
        const auto& generation = snapshot.at("bane_generation");
        if (!generation.is_string() || generation.get_ref<const std::string&>().size() != 32) return false;
        visit.generation = generation.get<std::string>();
    }
    for (const auto& value : *ids) {
        if (!value.is_number_unsigned() || value >= SIZE_MAX) return false;
        const auto index = value.get<size_t>();
        for (unsigned i = 0; i < visit.count; ++i) if (visit.indices[i] == index) return false;
        visit.indices[visit.count++] = index;
    }
    return true;
}
