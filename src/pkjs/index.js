/* Daylight Glance phone bridge: Open-Meteo weather and local solar geometry. */
var WEATHER_CACHE_KEY = 'daylightGlanceWeather';
var WEATHER_MAX_AGE = 30 * 60 * 1000;
var SUNRISE_ALTITUDE = -0.833;

function normalizeMinute(minute) {
  return ((Math.round(minute) % 1440) + 1440) % 1440;
}

function formatTime(minute) {
  var value = normalizeMinute(minute);
  var hours = Math.floor(value / 60);
  var minutes = value % 60;
  return (hours < 10 ? '0' : '') + hours + ':' + (minutes < 10 ? '0' : '') + minutes;
}

function localClockMinute(date, utcMinute) {
  var midnight = new Date(date.getFullYear(), date.getMonth(), date.getDate()).getTime();
  var utcDay = Math.floor(midnight / 86400000) * 86400000;
  var localTime = new Date(utcDay + utcMinute * 60000);
  return localTime.getHours() * 60 + localTime.getMinutes();
}

function calculateSolar(date, latitude, longitude) {
  var day = Math.floor((date - new Date(date.getFullYear(), 0, 0)) / 86400000);
  var yearLength = new Date(date.getFullYear(), 1, 29).getMonth() === 1 ? 366 : 365;
  var gamma = 2 * Math.PI / yearLength * (day - 1);
  var equationOfTime = 229.18 * (0.000075 + 0.001868 * Math.cos(gamma) -
    0.032077 * Math.sin(gamma) - 0.014615 * Math.cos(2 * gamma) -
    0.040849 * Math.sin(2 * gamma));
  var declination = 0.006918 - 0.399912 * Math.cos(gamma) +
    0.070257 * Math.sin(gamma) - 0.006758 * Math.cos(2 * gamma) +
    0.000907 * Math.sin(2 * gamma) - 0.002697 * Math.cos(3 * gamma) +
    0.00148 * Math.sin(3 * gamma);
  var latitudeRadians = latitude * Math.PI / 180;
  var sinLatitude = Math.sin(latitudeRadians);
  var cosLatitude = Math.cos(latitudeRadians);
  var sinDeclination = Math.sin(declination);
  var cosDeclination = Math.cos(declination);
  var maxAltitude = Math.asin(sinLatitude * sinDeclination +
    cosLatitude * cosDeclination) * 180 / Math.PI;
  var minAltitude = Math.asin(sinLatitude * sinDeclination -
    cosLatitude * cosDeclination) * 180 / Math.PI;
  var noonUtc = 720 - 4 * longitude - equationOfTime;
  var noon = normalizeMinute(localClockMinute(date, noonUtc));

  function crossing(altitude, evening) {
    var denominator = cosLatitude * cosDeclination;
    var cosine = (Math.sin(altitude * Math.PI / 180) -
      sinLatitude * sinDeclination) / denominator;
    if (cosine <= -1) return { alwaysAbove: true };
    if (cosine >= 1) return { alwaysBelow: true };
    var hourAngle = Math.acos(cosine) * 180 / Math.PI;
    return { minute: noonUtc + (evening ? 1 : -1) * hourAngle * 4 };
  }

  var horizon = crossing(SUNRISE_ALTITUDE, false);
  var state = minAltitude >= SUNRISE_ALTITUDE ? 1 :
    (maxAltitude <= SUNRISE_ALTITUDE ? 2 : 0);
  return {
    noon: noon,
    declination: declination * 180 / Math.PI,
    state: state,
    sunrise: state === 0 ? formatTime(localClockMinute(date, horizon.minute)) : '--:--',
    sunset: state === 0 ? formatTime(localClockMinute(date, noonUtc +
      (noonUtc - horizon.minute))) : '--:--'
  };
}

function readWeatherCache() {
  try {
    var value = localStorage.getItem(WEATHER_CACHE_KEY);
    if (!value) return null;
    var cache = JSON.parse(value);
    if (!cache || typeof cache.savedAt !== 'number' ||
        typeof cache.temperature !== 'number' ||
        typeof cache.high !== 'number' || typeof cache.low !== 'number' ||
        typeof cache.localDate !== 'string') return null;
    return cache;
  } catch (error) {
    console.log('Weather cache read failed: ' + error);
    return null;
  }
}

function send(payload) {
  Pebble.sendAppMessage(payload, function() {}, function(error) {
    console.log('Watch data send failed: ' + JSON.stringify(error));
  });
}

function solarPayload(latitude, longitude, date) {
  var solar = calculateSolar(date, latitude, longitude);
  return {
    Sunrise: solar.sunrise,
    Sunset: solar.sunset,
    SolarLatitude: Math.round(latitude * 10000),
    SolarDeclination: Math.round(solar.declination * 10000),
    SolarNoon: Math.round(solar.noon),
    SolarState: solar.state,
    SolarValid: true
  };
}

function cachedWeatherPayload(cache, status) {
  if (!cache) {
    return {
      Temperature: '--',
      High: '--',
      Low: '--',
      WeatherStatus: status,
      WeatherUpdatedAt: 0
    };
  }
  return {
    Temperature: Math.round(cache.temperature) + '°',
    High: Math.round(cache.high) + '°',
    Low: Math.round(cache.low) + '°',
    WeatherStatus: status,
    WeatherUpdatedAt: Math.floor(cache.savedAt / 1000)
  };
}

function sendFallback(cache, status, solar) {
  var payload = cachedWeatherPayload(cache, status);
  if (solar) {
    for (var key in solar) payload[key] = solar[key];
  } else {
    payload.Sunrise = '--:--';
    payload.Sunset = '--:--';
    payload.SolarValid = false;
    payload.SolarState = 0;
  }
  send(payload);
}

function fetchWeather() {
  var cache = readWeatherCache();
  if (!navigator.geolocation || !navigator.geolocation.getCurrentPosition) {
    sendFallback(cache, cache ? 'Stale; no location' : 'Location unavailable', null);
    return;
  }

  navigator.geolocation.getCurrentPosition(function(position) {
    var latitude = position.coords.latitude;
    var longitude = position.coords.longitude;
    if (!isFinite(latitude) || latitude < -90 || latitude > 90 ||
        !isFinite(longitude) || longitude < -180 || longitude > 180) {
      sendFallback(cache, cache ? 'Stale; no location' : 'Location unavailable', null);
      return;
    }
    var now = new Date();
    var solar = solarPayload(latitude, longitude, now);
    var cacheAge = cache ? Date.now() - cache.savedAt : Infinity;
    var localDate = now.getFullYear() + '-' + (now.getMonth() + 1) + '-' + now.getDate();
    if (cache && cache.localDate === localDate && cacheAge < WEATHER_MAX_AGE) {
      sendFallback(cache, 'Weather cached', solar);
      return;
    }

    var url = 'https://api.open-meteo.com/v1/forecast?latitude=' +
      encodeURIComponent(latitude) + '&longitude=' + encodeURIComponent(longitude) +
      '&current=temperature_2m,weather_code&daily=temperature_2m_max,temperature_2m_min' +
      '&temperature_unit=fahrenheit&timezone=auto&forecast_days=1';
    var request = new XMLHttpRequest();
    request.timeout = 15000;
    request.onload = function() {
      if (request.status !== 200) {
        sendFallback(cache, cache ? 'Weather stale' : 'Weather unavailable', solar);
        return;
      }
      try {
        var data = JSON.parse(request.responseText);
        var current = data.current;
        var daily = data.daily;
        var high = daily.temperature_2m_max[0];
        var low = daily.temperature_2m_min[0];
        if (!current || !isFinite(current.temperature_2m) ||
            !isFinite(high) || !isFinite(low) || !isFinite(current.weather_code)) {
          throw new Error('Weather response is missing numeric values');
        }
        var fresh = {
          temperature: current.temperature_2m,
          high: high,
          low: low,
          weatherCode: current.weather_code,
          localDate: localDate,
          savedAt: Date.now()
        };
        try {
          localStorage.setItem(WEATHER_CACHE_KEY, JSON.stringify(fresh));
        } catch (storageError) {
          console.log('Weather cache write failed: ' + storageError);
        }
        var payload = cachedWeatherPayload(fresh, 'Weather code ' + fresh.weatherCode);
        for (var key in solar) payload[key] = solar[key];
        send(payload);
      } catch (error) {
        console.log('Weather response parse failed: ' + error);
        sendFallback(cache, cache ? 'Weather stale' : 'Weather unavailable', solar);
      }
    };
    request.onerror = function() {
      sendFallback(cache, cache ? 'Weather stale' : 'Weather unavailable', solar);
    };
    request.ontimeout = function() {
      sendFallback(cache, cache ? 'Weather stale' : 'Weather unavailable', solar);
    };
    request.open('GET', url, true);
    request.send();
  }, function(error) {
    console.log('Location unavailable: ' + error.message);
    sendFallback(cache, cache ? 'Stale; no location' : 'Location unavailable', null);
  }, { timeout: 15000, maximumAge: 600000 });
}

if (typeof module !== 'undefined' && module.exports) {
  module.exports = { calculateSolar: calculateSolar };
}

Pebble.addEventListener('ready', fetchWeather);
Pebble.addEventListener('appmessage', function(event) {
  if (event.payload && event.payload.Refresh) fetchWeather();
});
