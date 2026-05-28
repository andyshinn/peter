#pragma once

class IPeterEvents {
public:
    virtual ~IPeterEvents() = default;
    virtual void onRx() = 0;
    virtual void onAdvertSent() = 0;
};

template <int N>
class PeterEventBroadcaster : public IPeterEvents {
    IPeterEvents* _listeners[N] = {0};
    int _count = 0;
public:
    bool add(IPeterEvents* l) {
        if (_count >= N) return false;
        _listeners[_count++] = l;
        return true;
    }
    void onRx() override {
        for (int i = 0; i < _count; i++) _listeners[i]->onRx();
    }
    void onAdvertSent() override {
        for (int i = 0; i < _count; i++) _listeners[i]->onAdvertSent();
    }
};
