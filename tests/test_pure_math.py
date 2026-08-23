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


# =============================================================================
# Extra: edge cases e cenarios que quase apanharam bugs
# =============================================================================

class TestStickToAngleEdgeCases(unittest.TestCase):
    """Casos de fronteira que apanharam bugs no passado."""

    def test_intermediate_smoothly_interpolated(self):
        # Valores entre deadZone e 512 devem interpolar sem descontinuidades
        angles = [stick_to_angle(s) for s in range(DEAD_ZONE + 1, 513, 20)]
        # Diferencas consecutivas devem ser aproximadamente constantes
        diffs = [angles[i+1] - angles[i] for i in range(len(angles) - 1)]
        # Variacao maxima entre diffs consecutivas < 10% da diff media
        avg_diff = sum(diffs) / len(diffs)
        max_dev = max(abs(d - avg_diff) for d in diffs)
        self.assertLess(max_dev / avg_diff, 0.10,
                        msg=f"interpolacao nao-linear detectada; diffs={diffs}")

    def test_stick_at_exactly_negative_512(self):
        self.assertAlmostEqual(stick_to_angle(-512), MIN_ANGLE, places=5)

    def test_stick_output_never_nan_or_inf(self):
        for s in (-9999, -1000, -513, -100, 0, 100, 513, 1000, 9999):
            angle = stick_to_angle(s)
            self.assertFalse(math.isnan(angle), f"NaN em stick={s}")
            self.assertFalse(math.isinf(angle), f"Inf em stick={s}")


class TestStickToVelocityEdgeCases(unittest.TestCase):

    def test_at_deadzone_exact_returns_zero(self):
        self.assertEqual(stick_to_velocity(DEAD_ZONE), 0.0)
        self.assertEqual(stick_to_velocity(-DEAD_ZONE), 0.0)

    def test_just_beyond_deadzone_nonzero(self):
        # Fora da dead zone deve dar velocidade nao-zero (embora pequena)
        v = stick_to_velocity(DEAD_ZONE + 1)
        self.assertGreater(v, 0.0)
        # E deve ser bastante mais pequena que a maxima
        self.assertLess(v, stick_to_velocity(512) * 0.01)

    def test_never_nan_or_inf(self):
        for s in (-9999, -513, -100, 0, 100, 513, 9999):
            v = stick_to_velocity(s)
            self.assertFalse(math.isnan(v), f"NaN em stick={s}")
            self.assertFalse(math.isinf(v), f"Inf em stick={s}")

    def test_saturation_input_matches_512(self):
        # Valores acima de 512 nao aumentam mais (nao ha upper bound explicito
        # mas testamos que o resultado se mantem finito e crescente)
        v_512 = stick_to_velocity(512)
        v_1000 = stick_to_velocity(1000)
        # Pode continuar a crescer (formula nao satura), mas nunca deve
        # explodir absurdamente
        self.assertLess(v_1000 / v_512, 5.0)


class TestSmoothDampEdgeCases(unittest.TestCase):

    def test_negative_to_positive_target(self):
        current, vel = -50.0, 0.0
        for _ in range(200):
            current, vel = smooth_damp(current, 50.0, vel)
        self.assertAlmostEqual(current, 50.0, places=1)

    def test_tiny_target_change(self):
        # Mover de 90 para 90.01 deve funcionar sem oscilacao
        current, vel = 90.0, 0.0
        for _ in range(100):
            current, vel = smooth_damp(current, 90.01, vel)
        self.assertAlmostEqual(current, 90.01, places=3)

    def test_large_step_still_stable(self):
        # Um step 5x maior do que o normal (100ms em vez de 20ms)
        current, vel = 0.0, 0.0
        for _ in range(50):
            current, vel = smooth_damp(current, 100.0, vel, step=0.1)
        # Deve convergir sem explodir; pode haver algum overshoot com step grande
        self.assertGreater(current, 90.0)
        self.assertLess(abs(current), 200.0)

    def test_moving_target(self):
        # Alvo que se move continuamente; sistema deve seguir com atraso mas
        # sem instabilidade
        current, vel = 0.0, 0.0
        max_seen = 0.0
        for step_i in range(200):
            target = step_i * 0.5  # rampa
            current, vel = smooth_damp(current, target, vel)
            max_seen = max(max_seen, abs(current - target))
        # O atraso deve ser limitado (proporcional a smoothTime)
        self.assertLess(max_seen, 30.0)

    def test_reset_vel_after_mode_toggle(self):
        # Cenario: cabeca a mover, utilizador toggla o modo -> velocidade e
        # reset. Simulamos criando novo filtro com vel=0.
        current = 100.0
        vel_before = 45.0  # como se estivesse a mover activamente
        # Simular "mode toggle": zerar vel
        vel_after = 0.0
        # Novo alvo, mesma current
        new_target = 90.0
        c1, _ = smooth_damp(current, new_target, vel_before)
        c2, _ = smooth_damp(current, new_target, vel_after)
        # Com vel != 0 (arrastando), a trajectoria e diferente da vel=0.
        # Verifica que o reset efectivamente muda a trajectoria.
        self.assertNotAlmostEqual(c1, c2, places=2)


class TestDeadHandRecoveryScenario(unittest.TestCase):
    """
    Cenario do bug A da v2.3.2: gamepad desconecta com stick empurrado.
    Antes do fix, servoTask continuava a usar ultima stick position; depois
    do fix, inputTask envia (0,0) e cabeca regressa ao centro.
    """

    def test_absolute_mode_returns_to_center_after_zero_stick(self):
        # Simula: cabeca estava em MAX_ANGLE, agora stick=0 (forcado por fix)
        angle = MAX_ANGLE
        vel = 0.0
        target_after_disconnect = stick_to_angle(0)  # centro
        for _ in range(200):
            angle, vel = smooth_damp(angle, target_after_disconnect, vel)
        self.assertAlmostEqual(angle, 90.0, places=1,
                               msg="dead-hand fix nao regressa ao centro")

    def test_incremental_mode_stops_after_zero_stick(self):
        # Simula: cabeca em movimento incremental, gamepad desconecta,
        # stick agora e 0 -> target_vel = 0 -> vel smooth_damp para 0.
        angle = 100.0
        vel = 100.0  # em movimento activo
        target_vel = stick_to_velocity(0)
        self.assertEqual(target_vel, 0.0)
        vel_damp = 0.0
        for _ in range(200):
            vel, vel_damp = smooth_damp(vel, target_vel, vel_damp)
            angle = constrain_local(angle + vel * (SERVO_TICK_MS / 1000.0),
                                     MIN_ANGLE, MAX_ANGLE)
        # Velocidade deve ter descido a essencialmente zero
        self.assertAlmostEqual(vel, 0.0, places=2)


class TestSmoothDampInvariants(unittest.TestCase):
    """Propriedades matematicas que devem ser sempre verdadeiras."""

    def test_deterministic(self):
        # Mesmo input deve dar mesmo output
        c1, v1 = smooth_damp(10.0, 100.0, 5.0)
        c2, v2 = smooth_damp(10.0, 100.0, 5.0)
        self.assertEqual(c1, c2)
        self.assertEqual(v1, v2)

    def test_velocity_bounded_during_convergence(self):
        # Convergindo de 0 para 100, a velocidade nao deve nunca ultrapassar
        # um valor razoavel (proporcional a distancia / smoothTime).
        current, vel = 0.0, 0.0
        max_vel = 0.0
        for _ in range(100):
            current, vel = smooth_damp(current, 100.0, vel)
            max_vel = max(max_vel, abs(vel))
        # Bound teorico para critically damped: v_max ~ 0.74 * distance / smoothTime
        theoretical_bound = 100.0 / SMOOTH_TIME  # limite generoso
        self.assertLess(max_vel, theoretical_bound)

    def test_no_nan_with_extreme_inputs(self):
        # Combinacoes extremas nao devem produzir NaN
        cases = [
            (0.0, 0.0, 0.0),          # tudo zero
            (1e6, -1e6, 1e6),         # valores grandes
            (0.0, 1e-6, 0.0),         # alvo minusculo
            (1.0, 1.0, 0.0),          # ja no alvo
        ]
        for current, target, vel in cases:
            c, v = smooth_damp(current, target, vel)
            self.assertFalse(math.isnan(c), f"NaN em ({current},{target},{vel})")
            self.assertFalse(math.isnan(v), f"NaN vel em ({current},{target},{vel})")
            self.assertFalse(math.isinf(c), f"Inf em ({current},{target},{vel})")

    def test_vel_output_matches_state_transition(self):
        # Se corres duas vezes com vel actualizada, o segundo passo continua
        # a trajectoria (nao reseta).
        c1, v1 = smooth_damp(0.0, 100.0, 0.0)
        c2, v2 = smooth_damp(c1, 100.0, v1)
        # c2 deve estar entre c1 e 100 (convergindo)
        self.assertGreater(c2, c1)
        self.assertLess(c2, 100.0)


class TestBootBehavior(unittest.TestCase):
    """Cenarios de boot: nenhum stick, nenhum controle, estado inicial."""

    def test_no_stick_input_holds_center(self):
        # Boot: stickX=0, stickY=0, angle=90. Sem input, cabeca fica em 90.
        angle = 90.0
        vel = 0.0
        target = stick_to_angle(0)
        for _ in range(100):
            angle, vel = smooth_damp(angle, target, vel)
        self.assertEqual(angle, 90.0)  # exactamente, sem drift
        self.assertEqual(vel, 0.0)

    def test_dead_hand_recovery_matches_boot_behavior(self):
        # Depois de disconnect, inputTask forca stick=(0,0). Deve comportar-se
        # como boot inicial: convergir para 90 e parar la.
        angle = 130.0  # onde ficou preso
        vel = 0.0      # SmoothDamp interno; nao a velocidade fisica do servo
        for _ in range(300):
            angle, vel = smooth_damp(angle, stick_to_angle(0), vel)
        self.assertAlmostEqual(angle, 90.0, places=2)
        self.assertAlmostEqual(vel, 0.0, places=2)


if __name__ == '__main__':
    unittest.main(verbosity=2)
