// A program as it is translated: its places, each as many times as the pipelines can be different there. One node is one pair with everything known about the moment in which it begins, so its text needs to ask nothing.
//
// What makes two moments different is only what somebody can still see (Pipeline::settle). A loop whose second round finds Q where the first did not has two nodes for each pair until they are alike again. When a place
// would get more than `states` of them, the next one leaves the translation: run_on follows the pipelines while the program runs.
#pragma once

#include "analyse/places.hpp"

namespace nue::legacy::ps2::vu_recomp {

struct Limits {
    unsigned states = 16;                                        // for one place
    unsigned waits = 4;                                          // for one XGKICK: how many different lengths of the wait for the packet before
    unsigned nodes = 20000;                                      // for one program
};

// What reads the lists of Flight. A bit for each version, kVersions for each list: which values the rest of the program can ask for
struct Lists {
    enum List : unsigned { mac, low, tally, clip, old, count };
    uint32_t bits = 0;
    static constexpr uint32_t bit(List list, unsigned version) { return 1u << (list * kVersions + version); }
    bool has(List list, unsigned version) const { return (bits & bit(list, version)) != 0; }
    void add(List list, unsigned version) { bits |= bit(list, version); }
    unsigned of(List list) const { return bits >> list * kVersions & 31; }
    void set(List list, unsigned versions) { bits = (bits & ~(31u << list * kVersions)) | (versions & 31) << list * kVersions; }
};

struct Edge {
    enum Kind : uint8_t {
        always, taken, not_taken, landing,                       // as Follower
        elsewhere,                                               // a register that is none of the landings
        waited                                                   // the packet before the last one held the program up, `cycles` cycles at most (0: any number)
    };
    Kind kind = always;
    int node = -1;                                               // -1: it leaves, by `way`
    unsigned way = 0;
    bool waits = false;                                          // it leaves, and the wait itself is still to come
    uint32_t landing_at = 0;
    unsigned cycles = 0;
    Arrivals arrivals;
};

struct Node {
    unsigned place = 0;
    Pipeline before;                                             // as the pair before it left things
    Pipeline state;                                              // as this pair begins
    unsigned cycles = 0;                                         // from one to the other
    Arrivals arrivals;                                           // and what arrived
    std::vector<Edge> edges;                                     // in the order in which they are asked
    unsigned natural = 0;                                        // behind an XGKICK: cycles until the next pair begins, if no packet holds it up
    unsigned enters = 0;                                         // how many edges come here
    bool follows = false;                                        // only from the node written before it: no label
    unsigned rest = 0;                                           // of the last pair: cycles until everything has arrived
    Arrivals last_arrivals;
    Lists live_after, live;                                      // after this pair, and before it
};

struct Leave { Place place; bool jump = false; Pipeline state; };

class Graph {
public:
    Graph(const Code& code, const Places& places, const Limits& limits);
    const std::vector<Node>& nodes() const { return nodes_; }    // the first one is the start
    const std::vector<Leave>& leaves() const { return leaves_; }
    unsigned over() const { return over_; }                      // edges that leave because there would be too much

private:
    int node(unsigned place, const Pipeline& state);             // -1: too many
    void connect(unsigned from);
    Edge edge(Edge::Kind kind, unsigned place, Pipeline state, Arrivals arrivals);
    Edge leave(Edge::Kind kind, const Place& place, bool jump, const Pipeline& state);
    void packets(std::vector<Edge>& edges, unsigned place, const Pipeline& state);
    void find_live();

    const Code& code_;
    const Places& places_;
    const Limits limits_;
    std::vector<Node> nodes_;
    std::vector<Leave> leaves_;
    std::vector<std::vector<unsigned>> at_place_;                // the nodes of each place
    unsigned over_ = 0;
};

}  // namespace nue::legacy::ps2::vu_recomp
