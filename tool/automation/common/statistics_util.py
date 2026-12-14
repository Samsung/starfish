"""Summary statistics for passing measurements."""


def distribution(values):
    if not values:
        return None
    values = sorted(values)

    def quantile(q):
        position = (len(values) - 1) * q
        lower = int(position)
        upper = min(lower + 1, len(values) - 1)
        return values[lower] + (values[upper] - values[lower]) * (position - lower)

    result = {'samples': len(values), 'median': quantile(.5),
              'min': values[0], 'max': values[-1]}
    if len(values) >= 5:
        q1, q3 = quantile(.25), quantile(.75)
        iqr = q3 - q1
        inside = [x for x in values if q1 - 1.5 * iqr <= x <= q3 + 1.5 * iqr]
        result.update(q1=q1, q3=q3, iqr=iqr, whiskers=[inside[0], inside[-1]],
                      outliers=len(values) - len(inside))
    return result
