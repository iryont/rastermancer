/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef EXCLUSIVE_H
#define EXCLUSIVE_H

#include <core/renderer.h>

// pointer which holds the lock of the graphics card until the end of the statement that uses it,
// some games draw their mouse pointer or a film with another thread
template<typename T>
class Exclusive
{
public:
    Exclusive(T& object) : m_object(&object) { }

    auto operator->() const { return Access{std::lock_guard(g_renderer), m_object}; }
    T* get() const { return m_object; }

private:
    struct Access
    {
        T* operator->() const { return object; }

        std::lock_guard<Renderer> lock;
        T* object;
    };

    T* m_object;
};

#endif
