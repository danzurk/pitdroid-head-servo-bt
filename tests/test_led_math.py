"""
Testes da matematica dos efeitos LED (fire trail, pulse breathing, cycling).
Estas funcoes estao portadas em pure_math.py e devem ser mantidas em sync
com as funcoes em PitDroid_Head.ino (ledEffectFire, ledEffectRedPulse, ledTask).
"""

import unittest

from pure_math import (
    fire_trail_indices, fire_advance, pulse_step, next_led_mode,
    orange_pulse_color, LED_COUNT_RING,
)


class TestFireRing(unittest.TestCase):

    def test_main_pixel_full_color(self):
        pixels = fire_trail_indices(5)
        idx, color = pixels[0]
        self.assertEqual(idx, 5)
        self.assertEqual(color, (255, 100, 0))  # laranja principal

    def test_trail_two_pixels_behind(self):
        pixels = fire_trail_indices(5)
        indices = [p[0] for p in pixels]
        self.assertEqual(indices, [5, 4, 3])  # principal + 2 trailing

    def test_trail_colors_fade(self):
        pixels = fire_trail_indices(5)
        _, main_color = pixels[0]
        _, trail1 = pixels[1]
        _, trail2 = pixels[2]
        # Cada trail deve ser mais escuro que o anterior
        self.assertGreater(main_color[0], trail1[0])
        self.assertGreater(trail1[0], trail2[0])
        # Verificacao dos valores exactos (divisao inteira do .ino)
        self.assertEqual(trail1, (127, 50, 0))   # 255//2, 100//2
        self.assertEqual(trail2, (85, 33, 0))    # 255//3, 100//3

    def test_trail_wraps_around_zero(self):
        # Se o principal esta no indice 0, os trails devem estar em 12 e 11.
        pixels = fire_trail_indices(0)
        indices = [p[0] for p in pixels]
        self.assertEqual(indices, [0, 12, 11])

    def test_trail_wraps_around_index_1(self):
        pixels = fire_trail_indices(1)
        indices = [p[0] for p in pixels]
        self.assertEqual(indices, [1, 0, 12])

    def test_advance_cycles_through_ring(self):
        idx = 0
        for i in range(1, LED_COUNT_RING + 1):
            idx = fire_advance(idx)
            self.assertEqual(idx, i % LED_COUNT_RING)

    def test_advance_full_cycle_returns_to_start(self):
        idx = 0
        for _ in range(LED_COUNT_RING):
            idx = fire_advance(idx)
        self.assertEqual(idx, 0)

    def test_all_indices_reachable(self):
        seen = set()
        idx = 0
        for _ in range(LED_COUNT_RING):
            seen.add(idx)
            idx = fire_advance(idx)
        self.assertEqual(seen, set(range(LED_COUNT_RING)))


class TestPulseStep(unittest.TestCase):

    def test_increases_when_ascending(self):
        b, inc = pulse_step(50, True, 5)
        self.assertEqual(b, 55)
        self.assertTrue(inc)

    def test_decreases_when_descending(self):
        b, inc = pulse_step(50, False, 5)
        self.assertEqual(b, 45)
        self.assertFalse(inc)

    def test_clamps_at_max_and_inverts(self):
        b, inc = pulse_step(253, True, 5)   # 253 + 5 = 258 -> clamp to 255
        self.assertEqual(b, 255)
        self.assertFalse(inc)

    def test_clamps_at_min_and_inverts(self):
        b, inc = pulse_step(3, False, 5)    # 3 - 5 = -2 -> clamp to 0
        self.assertEqual(b, 0)
        self.assertTrue(inc)

    def test_exact_max_inverts(self):
        b, inc = pulse_step(250, True, 5)   # 250 + 5 = 255 exactly
        self.assertEqual(b, 255)
        self.assertFalse(inc)

    def test_exact_min_inverts(self):
        b, inc = pulse_step(5, False, 5)    # 5 - 5 = 0 exactly
        self.assertEqual(b, 0)
        self.assertTrue(inc)

    def test_full_breathe_cycle_fire_speed(self):
        # Simula um ciclo completo com delta=5 (velocidade do fire pulse).
        # Deve completar a subida em <= 52 passos (0->255 em passos de 5) e
        # a descida noutros ~52. Verifica que apos 200 passos volta a algo baixo.
        b, inc = 0, True
        max_seen = 0
        for _ in range(200):
            b, inc = pulse_step(b, inc, 5)
            max_seen = max(max_seen, b)
        self.assertEqual(max_seen, 255)
        # Depois de 200 passos, ja andou uma vez para cima e comecou a descer
        # (subida ~51 passos, descida ~51 = 102, restam 98 para outro semi-ciclo)
        # Nao verificamos posicao exacta, so que nao ficou preso no maximo.
        self.assertLess(b, 200)

    def test_never_out_of_bounds(self):
        b, inc = 0, True
        for _ in range(1000):
            b, inc = pulse_step(b, inc, 5)
            self.assertGreaterEqual(b, 0)
            self.assertLessEqual(b, 255)

    def test_red_pulse_delta_3(self):
        # Delta 3 do ledEffectRedPulse
        b, inc = 253, True
        b, inc = pulse_step(b, inc, 3)  # 253+3=256 -> 255
        self.assertEqual(b, 255)
        self.assertFalse(inc)


class TestOrangePulseColor(unittest.TestCase):

    def test_full_brightness_gives_full_orange(self):
        r, g, blue = orange_pulse_color(255)
        self.assertEqual((r, g, blue), (255, 69, 0))

    def test_zero_brightness_gives_black(self):
        self.assertEqual(orange_pulse_color(0), (0, 0, 0))

    def test_half_brightness_gives_half_orange(self):
        r, g, blue = orange_pulse_color(127)
        # 255*127//255 = 127; 69*127//255 = 34
        self.assertEqual((r, g, blue), (127, 34, 0))

    def test_monotonic_with_brightness(self):
        prev = orange_pulse_color(0)
        for b in range(1, 256, 15):
            curr = orange_pulse_color(b)
            self.assertGreaterEqual(curr[0], prev[0])
            self.assertGreaterEqual(curr[1], prev[1])
            self.assertEqual(curr[2], 0)  # sempre 0 (nao ha azul no laranja)
            prev = curr


class TestLedModeCycling(unittest.TestCase):

    def test_cycles_through_all_four(self):
        modes = [next_led_mode(i) for i in range(4)]
        self.assertEqual(modes, [1, 2, 3, 0])  # OFF->FIRE->RED->STATIC->OFF

    def test_full_cycle_returns_to_start(self):
        m = 0
        for _ in range(4):
            m = next_led_mode(m)
        self.assertEqual(m, 0)

    def test_never_goes_out_of_range(self):
        m = 0
        for _ in range(100):
            m = next_led_mode(m)
            self.assertIn(m, (0, 1, 2, 3))


if __name__ == '__main__':
    unittest.main(verbosity=2)
