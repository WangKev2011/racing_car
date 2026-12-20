import type { CameraMode, CarId, CarSpec, SeasonId, BiomeId } from './types';

export const CAR_LIST: CarSpec[] = [
  {
    id: 'aventador',
    brand: 'LAMBORGHINI',
    brandZh: '兰博基尼',
    model: 'AVENTADOR SVJ',
    modelZh: '埃文塔多 SVJ',
    tagline: '蛮牛觉醒 · 自吸绝唱',
    description:
      '意大利 V12 猛兽，四轮驱动与ALA 2.0 主动空气动力学让它在弯道中如壁虎般贴地。',
    engine: 'V12 6.5L NA',
    engineZh: '6.5L V12 自然吸气',
    drivetrainZh: '四轮驱动',
    powerHp: 770,
    torqueNm: 720,
    weightKg: 1525,
    zeroTo100: 2.8,
    topSpeedKmh: 350,
    redline: 8700,
    idleRpm: 950,
    gearRatios: [3.09, 2.09, 1.47, 1.15, 0.92, 0.77, 0.63],
    finalDrive: 3.54,
    wheelRadius: 0.355,
    dragCdA: 0.78,
    downforce: 1.25,
    lengthM: 4.94,
    widthM: 2.1,
    heightM: 1.14,
    wheelbaseM: 2.72,
    accent: '#c8ff3d',
    paints: [
      { name: 'Blu Cepheus', nameZh: '天空蓝', hex: '#0099dc' },
      { name: 'Arancio Atlas', nameZh: '阿兰西奥橙', hex: '#ff6a12' },
      { name: 'Rosso Mars', nameZh: '火星红', hex: '#c9151c' },
      { name: 'Nero Nemesis', nameZh: '暗夜黑', hex: '#171a20' },
      { name: 'Champagne Gold', nameZh: '香槟金', hex: '#c99f48' },
      { name: 'Pearl White', nameZh: '珍珠白', hex: '#f0f0eb' },
    ],
    stats: { power: 88, handling: 87, speed: 89 },
  },
  {
    id: 'huayra',
    brand: 'PAGANI',
    brandZh: '帕加尼',
    model: 'HUAYRA R',
    modelZh: '风神 R',
    tagline: '碳钛艺术 · 风之雕塑',
    description:
      '帕加尼为赛道而生的 V12 自吸杰作，碳钛单体壳与主动空气动力学兼具艺术感与极致下压力。',
    engine: 'V12 6.0L NA',
    engineZh: '6.0L V12 自然吸气',
    drivetrainZh: '后轮驱动',
    powerHp: 850,
    torqueNm: 750,
    weightKg: 1250,
    zeroTo100: 2.9,
    topSpeedKmh: 370,
    redline: 9000,
    idleRpm: 1000,
    gearRatios: [3.15, 2.18, 1.58, 1.19, 0.94, 0.76, 0.62],
    finalDrive: 3.45,
    wheelRadius: 0.345,
    dragCdA: 0.72,
    downforce: 1.55,
    lengthM: 4.72,
    widthM: 2.08,
    heightM: 1.16,
    wheelbaseM: 2.7,
    accent: '#59d8ff',
    paints: [
      { name: 'Carbon', nameZh: '蓝碳黑', hex: '#202e40' },
      { name: 'Blu Francia', nameZh: '法兰西蓝', hex: '#1c4fd8' },
      { name: 'Viola Elettrico', nameZh: '电光紫', hex: '#6a2bd8' },
      { name: 'Rosso Corsa', nameZh: '赛道红', hex: '#c90f24' },
    ],
    stats: { power: 93, handling: 96, speed: 91 },
  },
  {
    id: 'veyron',
    brand: 'BUGATTI',
    brandZh: '布加迪',
    model: 'VEYRON 16.4',
    modelZh: '威龙 16.4',
    tagline: 'W16 图腾 · 陆地飞行器',
    description:
      '8.0L W16 四涡轮增压发动机，1001 匹马力与四驱系统，将极速与奢华推向工业艺术的高度。',
    engine: 'W16 8.0L QUAD-TURBO',
    engineZh: '8.0L W16 四涡轮增压',
    drivetrainZh: '四轮驱动',
    powerHp: 1001,
    torqueNm: 1250,
    weightKg: 1888,
    zeroTo100: 2.5,
    topSpeedKmh: 407,
    redline: 7000,
    idleRpm: 850,
    gearRatios: [2.87, 1.92, 1.42, 1.11, 0.9, 0.75, 0.62],
    finalDrive: 3.4,
    wheelRadius: 0.355,
    dragCdA: 0.86,
    downforce: 0.95,
    lengthM: 4.46,
    widthM: 1.99,
    heightM: 1.19,
    wheelbaseM: 2.71,
    accent: '#ffb340',
    paints: [
      { name: 'Bleu', nameZh: '法国蓝', hex: '#006ad7' },
      { name: 'Argent Liquide', nameZh: '液态银', hex: '#b9c1c9' },
      { name: 'Rouge Feu', nameZh: '熔岩红', hex: '#b3101a' },
      { name: 'Jaune Soleil', nameZh: '旭日黄', hex: '#f0b400' },
    ],
    stats: { power: 100, handling: 81, speed: 100 },
  },
];

export const CAR_BY_ID: Record<CarId, CarSpec> = Object.fromEntries(
  CAR_LIST.map((car) => [car.id, car]),
) as Record<CarId, CarSpec>;

export const CAMERA_MODES: CameraMode[] = ['chase', 'hood', 'cockpit', 'cinematic'];

export const CAMERA_LABELS: Record<CameraMode, { zh: string; en: string; hint: string }> = {
  chase: { zh: '追尾视角', en: 'CHASE', hint: '经典贴地跟车视角' },
  hood: { zh: '引擎盖视角', en: 'HOOD', hint: '引擎盖上的速度感' },
  cockpit: { zh: '座舱视角', en: 'COCKPIT', hint: '第一人称驾驶舱' },
  cinematic: { zh: '航拍视角', en: 'DRONE', hint: '高空电影感机位' },
};

export const SEASON_LABELS: Record<SeasonId, { zh: string; en: string; glyph: string }> = {
  spring: { zh: '春', en: 'SPRING', glyph: '✿' },
  summer: { zh: '夏', en: 'SUMMER', glyph: '☀' },
  autumn: { zh: '秋', en: 'AUTUMN', glyph: '🍁' },
  winter: { zh: '冬', en: 'WINTER', glyph: '❄' },
};

export const BIOME_LABELS: Record<BiomeId, { zh: string; en: string }> = {
  plains: { zh: '平原', en: 'PLAINS' },
  mountain: { zh: '山地', en: 'MOUNTAIN' },
  desert: { zh: '沙漠', en: 'DESERT' },
};

export const TOUCH_CONTROLS = [
  'steerLeft',
  'steerRight',
  'throttle',
  'brake',
  'boost',
] as const;

export type TouchControl = (typeof TOUCH_CONTROLS)[number];

export const DEFAULT_CAR_ID: CarId = 'aventador';
export const DEFAULT_PAINT_INDEX = 0;

export function getDefaultPaint(carId: CarId): string {
  return CAR_BY_ID[carId].paints[DEFAULT_PAINT_INDEX].hex;
}
