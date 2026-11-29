//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
#include "Core.h"

// The i.MXS has no hardware RNG: xorshift32 seeded from the free-running GPT1 counter.
static uint32_t s_state = 0x2545F491u;

static uint32_t Step()
{
    uint32_t x = s_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s_state = x;
    return x;
}

void CLR_RT_Random::Initialize()
{
    s_state ^= *(volatile uint32_t *)0x00202010; // GPT1 TCN
    if (s_state == 0)
    {
        s_state = 0x2545F491u;
    }
}

void CLR_RT_Random::Initialize(int seed)
{
    s_state = (uint32_t)seed ? (uint32_t)seed : 0x2545F491u;
}

uint32_t CLR_RT_Random::Next()
{
    return Step();
}

double CLR_RT_Random::NextDouble()
{
    return ((double)Step()) / ((double)0xFFFFFFFFu);
}

void CLR_RT_Random::NextBytes(unsigned char *buffer, unsigned int count)
{
    while (count--)
    {
        *buffer++ = (unsigned char)(Step() >> 8);
    }
}
