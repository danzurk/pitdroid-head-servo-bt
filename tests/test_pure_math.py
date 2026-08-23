"""
Testes das funcoes puras espelhadas em pure_math.py.
Cobrem invariantes matematicas: continuidade, monotonia, saturacao,
convergencia sem overshoot, simetria e preservacao de sinal.

Correr: python tests/run_tests.py
"""

import math
import unittest

from pure_math import (
    smooth_damp, stick_to_angle, stick_to_velocity,
    DEAD_ZONE, MIN_ANGLE, MAX_ANGLE, SPEED_FACTOR, SERVO_TICK_MS, SMOOTH_TIME,
)


class TestStickToAngle(unittest.TestCase):
    CENTER = (MAX_ANGLE + MIN_ANGLE) / 2  # 90.0

    def test_stick_zero_returns_center(self):
        self.assertAlmostEqual(stick_to_angle(0), self.CENTER)

    def test_within_deadzone_returns_center(self):
        for s in (-DEAD_ZONE + 1, -1, 0, 1, DEAD_ZONE - 1):
            self.assertAlmostEqual(stick_to_angle(s), self.CENTER,
                                   msg=f"stick={s}")

    def test_at_deadzone_boundary(self):
        # Fronteira |stick| == deadZone e considerada zona morta (< dead_zone)
        self.assertAlmostEqual(stick_to_angle(DEAD_ZONE), self.CENTER)
        self.assertAlmostEqual(stick_to_angle(-DEAD_ZONE), self.CENTER)

    def test_just_outside_deadzone_offset_from_center(self):
        # Um passo alem da zona morta deve dar valor proximo do centro mas != centro
        angle_pos = stick_to_angle(DEAD_ZONE + 1)
        angle_neg = stick_to_angle(-DEAD_ZONE - 1)
        self.assertGreater(angle_pos, self.CENTER)
        self.assertLess(angle_neg, self.CENTER)
        # Deve ser um offset muito pequeno
        self.assertLess(angle_pos - self.CENTER, 1.0)

    def test_maximum_stick_returns_max_angle(self):
        self.assertAlmostEqual(stick_to_angle(512), MAX_ANGLE)

    def test_minimum_stick_returns_min_angle(self):
        self.assertAlmostEqual(stick_to_angle(-512), MIN_ANGLE)

    def test_saturation_beyond_512(self):
        self.assertAlmostEqual(stick_to_angle(9999), MAX_ANGLE)
        self.assertAlmostEqual(stick_to_angle(-9999), MIN_ANGLE)

    def test_monotonic_increasing_in_positive_range(self):
        prev = stick_to_angle(DEAD_ZONE + 1)
        for s in range(DEAD_ZONE + 2, 513, 10):
            curr = stick_to_angle(s)
            self.assertGreaterEqual(curr, prev, msg=f"nao-monotonico em {s}")
            prev = curr

    def test_monotonic_decreasing_in_negative_range(self):
        prev = stick_to_angle(-DEAD_ZONE - 1)
        for s in range(-DEAD_ZONE - 2, -513, -10):
            curr = stick_to_angle(s)
            self.assertLessEqual(curr, prev, msg=f"nao-monotonico em {s}")
            prev = curr

    def test_symmetry_around_center(self):
        # angulo(+s) - centro deve ser igual a centro - angulo(-s) para s > deadzone
        for s in (100, 200, 300, 400, 500):
            offset_pos = stick_to_angle(s) - self.CENTER
            offset_neg = self.CENTER - stick_to_angle(-s)
            self.assertAlmostEqual(offset_pos, offset_neg, places=5,
                                   msg=f"assimetrico em stick={s}")

    def test_range_never_exceeds_limits(self):
        for s in range(-1000, 1001, 25):
            angle = stick_to_angle(s)
            self.assertGreaterEqual(angle, MIN_ANGLE)
            self.assertLessEqual(angle, MAX_ANGLE)


class TestStickToVelocity(unittest.TestCase):

    def test_zero_stick_zero_velocity(self):
        self.assertEqual(stick_to_velocity(0), 0.0)

    def test_within_deadzone_zero_velocity(self):
        for s in (-DEAD_ZONE + 1, -1, 0, 1, DEAD_ZONE - 1):
            self.assertEqual(stick_to_velocity(s), 0.0)

    def test_sign_preservation(self):
        self.assertGreater(stick_to_velocity(300), 0)
        self.assertLess(stick_to_velocity(-300), 0)

    def test_maximum_velocity_at_full_stick(self):
        # Formula: eased * (max - min) * speedFactor * (1000 / tick_ms)
        # No maximo (stick=512): eased=1.0, resultado = 90 * 0.05 * 50 = 225 graus/s
        expected = 1.0 * (MAX_ANGLE - MIN_ANGLE) * SPEED_FACTOR * (1000.0 / SERVO_TICK_MS)
        self.assertAlmostEqual(stick_to_velocity(512), expected)
        self.assertEqual(expected, 225.0)

    def test_quadratic_easing(self):
        # Metade do stick -> um quarto da velocidade (easing^2)
        v_half = stick_to_velocity(256)
        v_full = stick_to_velocity(512)
        self.assertAlmostEqual(v_half / v_full, 0.25, places=4)

    def test_symmetry(self):
        for s in (100, 200, 300, 400, 511):
            self.assertAlmostEqual(stick_to_velocity(s), -stick_to_velocity(-s),
                                   places=6, msg=f"assimetrico em stick={s}")

    def test_monotonic_in_positive_range(self):
        prev = stick_to_velocity(DEAD_ZONE + 1)
        for s in range(DEAD_ZONE + 2, 513, 20):
            curr = stick_to_velocity(s)
            self.assertGreaterEqual(curr, prev, msg=f"nao-monotonico em {s}")
            prev = curr


class TestSmoothDamp(unittest.TestCase):

    def test_converges_to_target(self):
        # De 0 -> 100, ao fim de 3 * smoothTime deve estar > 95%
        current, vel = 0.0, 0.0
        target = 100.0
        steps = int(3 * SMOOTH_TIME / (SERVO_TICK_MS / 1000.0))
        for _ in range(steps):
            current, vel = smooth_damp(current, target, vel)
        self.assertGreater(current, 95.0)
        self.assertLess(current, 100.5)

    def test_stays_at_target_if_already_there(self):
        current, vel = 100.0, 0.0
        for _ in range(50):
            current, vel = smooth_damp(current, 100.0, vel)
        self.assertAlmostEqual(current, 100.0, places=5)
        self.assertAlmostEqual(vel, 0.0, places=5)

    def test_no_overshoot_critical_damping(self):
        # Da propriedade fundamental do amortecimento critico: current
        # nunca deve ultrapassar target durante convergencia monotona.
        current, vel = 0.0, 0.0
        target = 100.0
        for _ in range(200):
            current, vel = smooth_damp(current, target, vel)
            self.assertLessEqual(current, target + 0.01,
                                 msg="overshoot detectado (nao critico)")

    def test_symmetric_convergence(self):
        # 0 -> 100 deve espelhar 100 -> 0 (mesma forma, sinal oposto)
        def trajectory(start, target):
            c, v = start, 0.0
            traj = []
            for _ in range(30):
                c, v = smooth_damp(c, target, v)
                traj.append(c - target)
            return traj

        traj_up = trajectory(0.0, 100.0)     # deve ser negativo, subindo
        traj_dn = trajectory(100.0, 0.0)     # deve ser positivo, descendo
        for a, b in zip(traj_up, traj_dn):
            self.assertAlmostEqual(a, -b, places=4)

    def test_velocity_zero_when_at_rest(self):
        current, vel = 0.0, 0.0
        for _ in range(10):
            current, vel = smooth_damp(current, 0.0, vel)
        self.assertAlmostEqual(vel, 0.0)

    def test_faster_smooth_time_reaches_faster(self):
        def steps_to_reach_target(smooth_t, threshold=0.95):
            c, v = 0.0, 0.0
            for i in range(1000):
                c, v = smooth_damp(c, 100.0, v, smooth_t=smooth_t)
                if c >= 100.0 * threshold:
                    return i
            return 1000

        fast = steps_to_reach_target(0.2)
        slow = steps_to_reach_target(0.5)
        self.assertLess(fast, slow)


class TestIntegration(unittest.TestCase):
    """Testes combinados que emulam cenarios do sistema real."""

    def test_absolute_mode_release_returns_to_center(self):
        # Cenario: utilizador solta o stick, cabeca deve regressar ao centro.
        current, vel = MAX_ANGLE, 0.0
        # Target da posicao correspondente a stick=0 (centro)
        center_target = stick_to_angle(0)
        # Correr por ~2s (mais que 3*smoothTime -> essencialmente convergido)
        steps = int(2.0 / (SERVO_TICK_MS / 1000.0))
        for _ in range(steps):
            current, vel = smooth_damp(current, center_target, vel)
        self.assertAlmostEqual(current, 90.0, places=1)

    def test_incremental_mode_hits_saturation(self):
        # Cenario: stick full para cima durante longo tempo em modo incremental.
        # Angulo deve saturar em maxAngle sem overflow.
        angle = 90.0
        vel = 0.0
        target_vel = stick_to_velocity(512)  # 225 graus/s
        dt = SERVO_TICK_MS / 1000.0
        for _ in range(500):  # 10 segundos
            vel, _ = smooth_damp(vel, target_vel, 0.0)  # simplificado
            angle = constrain_local(angle + vel * dt, MIN_ANGLE, MAX_ANGLE)
        self.assertAlmostEqual(angle, MAX_ANGLE, places=1)

    def test_deadzone_no_movement_when_still(self):
        # Cenario: stick ao centro (dentro da deadzone), cabeca fica parada.
        angle = 90.0
        vel = 0.0
        target = stick_to_angle(30)  # dentro da dead zone -> retorna centro
        self.assertEqual(target, 90.0)
        for _ in range(50):
            angle, vel = smooth_damp(angle, target, vel)
        self.assertAlmostEqual(angle, 90.0, places=5)


def constrain_local(v, lo, hi):
    return max(lo, min(hi, v))


if __name__ == '__main__':
    unittest.main(verbosity=2)
