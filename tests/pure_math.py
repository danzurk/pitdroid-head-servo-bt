"""
Portagem em Python das funcoes matematicas puras de PitDroid_Head.ino.

MANTER EM SINCRONIA COM O .ino. Se o algoritmo mudar la, actualizar aqui e
correr os testes:

    python tests/run_tests.py

As constantes espelham as do sketch. As funcoes espelham as versoes de
PitDroid_Head.ino em v2.3.0+.
"""

import math

# ---- Constantes (espelham PitDroid_Head.ino v2.3.0) --------------------------
DEAD_ZONE       = 50
MAX_ANGLE       = 135.0
MIN_ANGLE       = 45.0
SPEED_FACTOR    = 0.05
SMOOTH_TIME     = 0.35
SERVO_TICK_MS   = 20
SERVO_DT        = SERVO_TICK_MS / 1000.0


def constrain(value, low, high):
    """Equivalente Python de Arduino constrain()."""
    if value < low:
        return low
    if value > high:
        return high
    return value


def smooth_damp(current, target, vel, smooth_t=SMOOTH_TIME, step=SERVO_DT):
    """
    Filtro de 2a ordem criticamente amortecido (Game Programming Gems 4).
    Retorna (new_current, new_vel). No .ino, vel e passado por referencia.
    """
    omega = 2.0 / smooth_t
    x = omega * step
    exp_ = 1.0 / (1.0 + x + 0.48 * x * x + 0.235 * x * x * x)
    change = current - target
    temp = (vel + omega * change) * step
    new_vel = (vel - omega * temp) * exp_
    new_current = target + (change + temp) * exp_
    return new_current, new_vel


def stick_to_angle(stick):
    """Mapeia stick (-512..511) com dead zone linear -> [minAngle..maxAngle]."""
    center = (MAX_ANGLE + MIN_ANGLE) * 0.5
    if abs(stick) <= DEAD_ZONE:
        return center
    sign = 1.0 if stick > 0 else -1.0
    norm = (stick - sign * DEAD_ZONE) / (512.0 - DEAD_ZONE)
    norm = constrain(norm, -1.0, 1.0)
    return center + norm * (MAX_ANGLE - center)


def stick_to_velocity(stick):
    """Mapeia stick com easing quadratico -> velocidade em graus/s."""
    if abs(stick) <= DEAD_ZONE:
        return 0.0
    normalized = stick / 512.0
    eased = normalized * abs(normalized)
    return eased * (MAX_ANGLE - MIN_ANGLE) * SPEED_FACTOR * (1000.0 / SERVO_TICK_MS)
