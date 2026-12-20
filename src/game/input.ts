import type { DriveInput, TouchControl } from './types';

export type DiscreteAction =
  | 'start'
  | 'pause'
  | 'smart'
  | 'cameraNext'
  | 'camera1'
  | 'camera2'
  | 'camera3'
  | 'camera4'
  | 'seasonNext'
  | 'seasonPrevious'
  | 'reset';

const CONTINUOUS_KEYS = new Set([
  'KeyW',
  'KeyS',
  'KeyA',
  'KeyD',
  'ArrowUp',
  'ArrowDown',
  'ArrowLeft',
  'ArrowRight',
  'ShiftLeft',
  'ShiftRight',
  'Space',
]);

const DISCRETE_KEYS: Record<string, DiscreteAction> = {
  KeyF: 'smart',
  KeyC: 'cameraNext',
  Digit1: 'camera1',
  Digit2: 'camera2',
  Digit3: 'camera3',
  Digit4: 'camera4',
  Numpad1: 'camera1',
  Numpad2: 'camera2',
  Numpad3: 'camera3',
  Numpad4: 'camera4',
  KeyQ: 'seasonPrevious',
  KeyE: 'seasonNext',
  Escape: 'pause',
  KeyP: 'pause',
  KeyR: 'reset',
  Enter: 'start',
  NumpadEnter: 'start',
};

const TOUCH_KEYS: TouchControl[] = ['steerLeft', 'steerRight', 'throttle', 'brake', 'boost'];

function isTextEntry(target: EventTarget | null): boolean {
  if (!(target instanceof HTMLElement)) return false;
  const tag = target.tagName;
  if (tag === 'INPUT' || tag === 'TEXTAREA' || tag === 'SELECT') return true;
  return target.isContentEditable;
}

function isInteractive(target: EventTarget | null): boolean {
  if (!(target instanceof HTMLElement)) return false;
  return !!target.closest('button, a, input, select, textarea, [role="button"], [data-ui-interactive]');
}

/**
 * Keyboard + touch input aggregator. Continuous controls are polled each physics
 * step; discrete presses are delivered through the `onAction` callback.
 */
export class InputManager {
  private readonly keys = new Set<string>();
  private readonly touch: Record<TouchControl, boolean> = {
    steerLeft: false,
    steerRight: false,
    throttle: false,
    brake: false,
    boost: false,
  };
  private readonly onAction: (action: DiscreteAction) => void;
  private readonly onAnyKey?: () => void;
  private steeringAngle = 0;
  private attached = false;

  constructor(onAction: (action: DiscreteAction) => void, onAnyKey?: () => void) {
    this.onAction = onAction;
    this.onAnyKey = onAnyKey;
  }

  attach(): void {
    if (this.attached) return;
    this.attached = true;
    window.addEventListener('keydown', this.handleKeyDown, { passive: false });
    window.addEventListener('keyup', this.handleKeyUp, { passive: false });
    window.addEventListener('blur', this.handleBlur);
    document.addEventListener('visibilitychange', this.handleVisibility);
  }

  dispose(): void {
    if (!this.attached) return;
    this.attached = false;
    window.removeEventListener('keydown', this.handleKeyDown);
    window.removeEventListener('keyup', this.handleKeyUp);
    window.removeEventListener('blur', this.handleBlur);
    document.removeEventListener('visibilitychange', this.handleVisibility);
  }

  setTouch(control: TouchControl, pressed: boolean): void {
    if (TOUCH_KEYS.includes(control)) this.touch[control] = pressed;
  }

  clear(): void {
    this.steeringAngle = 0;
    this.keys.clear();
    for (const k of TOUCH_KEYS) this.touch[k] = false;
  }

  /** True while any key or touch control is being held (used to tame idle camera helpers). */
  anyHeld(): boolean {
    return this.keys.size > 0 || TOUCH_KEYS.some((k) => this.touch[k]);
  }

  buildInput(dt: number): DriveInput {
    const k = this.keys;
    const throttle =
      k.has('KeyW') || k.has('ArrowUp') || this.touch.throttle ? 1 : 0;
    const brake =
      k.has('KeyS') || k.has('ArrowDown') || this.touch.brake ? 1 : 0;
    const left = k.has('KeyA') || k.has('ArrowLeft') || this.touch.steerLeft ? 1 : 0;
    const right = k.has('KeyD') || k.has('ArrowRight') || this.touch.steerRight ? 1 : 0;
    const direction = right - left;
    if (this.steeringAngle * direction < 0) this.steeringAngle = 0;
    if (left && right) this.steeringAngle = 0;
    else this.steeringAngle = Math.max(-1, Math.min(1,
      this.steeringAngle + direction * dt * 3.2));
    const steer = this.steeringAngle;
    const boost =
      k.has('ShiftLeft') || k.has('ShiftRight') || this.touch.boost;
    const handbrake = k.has('Space');
    return {
      throttle,
      brake,
      steer,
      handbrake,
      boost,
      dt,
    };
  }

  private readonly handleKeyDown = (event: KeyboardEvent): void => {
    if (event.ctrlKey || event.metaKey || event.altKey) return;
    if (isTextEntry(event.target)) return;
    const code = event.code;
    const isContinuous = CONTINUOUS_KEYS.has(code);
    const action = DISCRETE_KEYS[code];
    if (!isContinuous && !action) return;

    this.onAnyKey?.();

    if (isContinuous) {
      this.keys.add(code);
      // Don't steal Space/Enter from a focused button; everything else is safe to consume.
      if (event.target instanceof HTMLElement && isInteractive(event.target)) {
        if (code !== 'Space' && !code.startsWith('Arrow')) event.preventDefault();
      } else {
        event.preventDefault();
      }
      return;
    }

    if (action) {
      // Discrete game keys never auto-repeat.
      if (event.repeat) {
        event.preventDefault();
        return;
      }
      // Enter should only start the game when focus is not on a UI control.
      if (action === 'start' && isInteractive(event.target)) return;
      event.preventDefault();
      this.onAction(action);
    }
  };

  private readonly handleKeyUp = (event: KeyboardEvent): void => {
    if (CONTINUOUS_KEYS.has(event.code)) {
      this.keys.delete(event.code);
      if (event.target instanceof HTMLElement && isInteractive(event.target)) {
        if (event.code !== 'Space' && !event.code.startsWith('Arrow')) event.preventDefault();
      } else {
        event.preventDefault();
      }
    }
  };

  private readonly handleBlur = (): void => {
    this.clear();
  };

  private readonly handleVisibility = (): void => {
    if (document.hidden) this.clear();
  };
}
