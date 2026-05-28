#pragma once

class EmaTracker {
    float _alpha;
    float _value = 0.0f;
    bool _has_sample = false;
public:
    explicit EmaTracker(float alpha) : _alpha(alpha) {}

    void add(float sample) {
        if (!_has_sample) {
            _value = sample;
            _has_sample = true;
        } else {
            _value = _value + _alpha * (sample - _value);
        }
    }

    void reset() {
        _has_sample = false;
        _value = 0.0f;
    }

    bool hasSample() const { return _has_sample; }
    float value() const { return _value; }
};
