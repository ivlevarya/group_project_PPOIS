const builtinMeasurementLabels = {
  water: { label: 'Водный баланс', unit: 'л' },
  blood_glucose: { label: 'Уровень сахара в крови', unit: 'ммоль/л' },
  blood_pressure: { label: 'Давление', unit: 'мм рт. ст.' },
  pulse: { label: 'Пульс', unit: 'уд/мин' },
  weight: { label: 'Вес', unit: 'кг' },
  sleep: { label: 'Сон', unit: 'ч' }
};

function measurementPresentation(type) {
  return builtinMeasurementLabels[type.builtin_code] ?? { label: type.name, unit: type.unit };
}

function measurementValue(reading) {
  const { value, secondary_value: secondary } = reading;
  return secondary == null ? value : `${value}/${secondary}`;
}

function formatMeasurementValue(code, value, unit) {
  if (code === 'sleep') {
    const totalMinutes = Math.round(value * 60);
    const hours = Math.floor(totalMinutes / 60);
    const minutes = totalMinutes % 60;
    return minutes ? `${hours} ч ${minutes} мин` : `${hours} ч`;
  }
  return unit ? `${value} ${unit}` : String(value);
}
