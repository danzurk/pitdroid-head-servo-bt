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


# ---- Portagem da matematica dos efeitos LED ---------------------------------
LED_COUNT_RING = 13


def fire_trail_indices(current_idx, ring_count=LED_COUNT_RING):
    """Devolve [(idx, (r,g,b)), ...] para o pixel principal + 2 trails.
    Espelha o loop do ledEffectFire."""
    result = [(current_idx, (255, 100, 0))]
    for i in (1, 2):
        trail = (current_idx - i + ring_count) % ring_count
        r = 255 // (i + 1)
        g = 100 // (i + 1)
        result.append((trail, (r, g, 0)))
    return result


def fire_advance(current_idx, ring_count=LED_COUNT_RING):
    """Proximo indice do fire ring."""
    return (current_idx + 1) % ring_count


def pulse_step(brightness, increasing, delta, brightness_max=255, brightness_min=0):
    """Um passo do pulse (breathing) com clamping. Devolve (new_brightness, new_increasing).
    Espelha o if/else no ledEffectFire (delta=5) e ledEffectRedPulse (delta=3)."""
    if increasing:
        brightness += delta
        if brightness >= brightness_max:
            return brightness_max, False
        return brightness, True
    else:
        brightness -= delta
        if brightness <= brightness_min:
            return brightness_min, True
        return brightness, False


def next_led_mode(current, num_modes=4):
    """Cicla ao proximo modo. Espelha `(mode + 1) % 4`."""
    return (current + 1) % num_modes


def orange_pulse_color(brightness):
    """Modulacao de laranja (FF4500 = 255, 69, 0) pela brilho.
    Espelha o calculo em ledEffectFire para o LED central."""
    r = (255 * brightness) // 255
    g = (69 * brightness) // 255
    return (r, g, 0)
