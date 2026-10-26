#pragma once
// Only native adapters own sessions; compiler helper calls run inside one.
class SoftFloatSession {
    int saved_errno;unsigned saved;
public:
    SoftFloatSession();
    ~SoftFloatSession();
    SoftFloatSession(const SoftFloatSession&)=delete;
    SoftFloatSession& operator=(const SoftFloatSession&)=delete;
};
