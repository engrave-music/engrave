/*
  Vamp feature extraction plugin for the BeatRoot beat tracker.

  Centre for Digital Music, Queen Mary, University of London.
  This file copyright 2011 Simon Dixon, Chris Cannam and QMUL.

  This program is free software; you can redistribute it and/or
  modify it under the terms of the GNU General Public License as
  published by the Free Software Foundation; either version 2 of the
  License, or (at your option) any later version.  See the file
  COPYING included with this distribution for more information.
*/

export module engrave.iex.midi.beatroot;

import loia;

export struct Event {
    double time;
    double salience;

    inline Event() : time(0), salience(0) {}

    inline Event(double t, double s) : time(t), salience(s) {}

    inline bool operator!=(const Event &e) const noexcept { return time != e.time || salience != e.salience; }
};

export typedef loia::Vec<Event> EventList;

export class AgentList;

export class AgentParameters {
public:
    static const double DEFAULT_POST_MARGIN_FACTOR;
    static const double DEFAULT_PRE_MARGIN_FACTOR;
    static const double DEFAULT_MAX_CHANGE;
    static const double DEFAULT_EXPIRY_TIME;

    inline AgentParameters()
        : postMarginFactor(DEFAULT_POST_MARGIN_FACTOR), preMarginFactor(DEFAULT_PRE_MARGIN_FACTOR), maxChange(DEFAULT_MAX_CHANGE),
          expiryTime(DEFAULT_EXPIRY_TIME) {}

    double postMarginFactor;
    double preMarginFactor;
    double maxChange;
    double expiryTime;
};

export class Agent {
public:
    int idNumber;
    double phaseScore;
    int beatCount;
    double beatInterval;
    double initialBeatInterval;
    double beatTime;
    double maxChange;
    EventList events;

    Agent(const AgentParameters &params, double ibi);
    Agent *clone() const;
    void accept(const Event &e, double err, int beats);
    bool considerAsBeat(const Event &e, AgentList &a);

    inline void fillBeats() { fillBeats(-1.0); }

    void fillBeats(double start);

private:
    static int idCounter;
    static const double INNER_MARGIN;
    static const double CONF_FACTOR;
    static const double DEFAULT_CORRECTION_FACTOR;

    double preMargin;
    double postMargin;
    double innerMargin;
    double correctionFactor;
    double expiryTime;
};

export class AgentList {
public:
    typedef loia::Vec<Agent *> Container;
    typedef Container::iterator iterator;

    inline bool empty() const { return list.empty(); }

    inline Container::iterator begin() { return list.begin(); }

    inline Container::iterator end() { return list.end(); }

    inline loia::usize size() const { return list.size(); }

    inline void push_back(Agent *a) { list.push_back(a); }

    static bool useAverageSalience;
    static const double DEFAULT_BI;
    static const double DEFAULT_BT;

    inline void add(Agent *a) { add(a, true); }

    void add(Agent *newAgent, bool sort);
    void sort();
    void remove(const iterator &itr);

    inline void beatTrack(const EventList &el, const AgentParameters &params) { beatTrack(el, params, -1.0); }

    void beatTrack(const EventList &el, const AgentParameters &params, double stop);
    Agent *bestAgent();

private:
    Container list;

    void removeDuplicates();
};

export class Induction {
public:
    static double clusterWidth;
    static double minIOI;
    static double maxIOI;
    static double minIBI;
    static double maxIBI;
    static int topN;

    static AgentList beatInduction(const AgentParameters &params, const EventList &events);

private:
    static int top(int low);
};

export namespace BeatTracker {

loia::Vec<double> beatTrack(const AgentParameters &params, const EventList &events, const EventList &beats);
loia::Vec<double> beatTrack(const AgentParameters &params, const EventList &events);
loia::Vec<double> beatTrack(const EventList &events);

} // namespace BeatTracker
