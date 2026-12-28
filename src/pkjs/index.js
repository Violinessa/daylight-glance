/* Daylight Glance phone bridge: public Open-Meteo data; no API key required. */
var lastFetch = 0;
function hhmm(iso) { return iso ? iso.slice(11,16) : '--:--'; }
function fetchWeather() {
  if (Date.now() - lastFetch < 30 * 60 * 1000) return;
  navigator.geolocation.getCurrentPosition(function(pos) {
    var lat=pos.coords.latitude, lon=pos.coords.longitude;
    var url='https://api.open-meteo.com/v1/forecast?latitude='+encodeURIComponent(lat)+
      '&longitude='+encodeURIComponent(lon)+
      '&current=temperature_2m,weather_code&daily=temperature_2m_max,temperature_2m_min,sunrise,sunset'+
      '&temperature_unit=fahrenheit&timezone=auto&forecast_days=1';
    var req=new XMLHttpRequest();
    req.open('GET',url,true);
    req.onload=function() {
      if(req.status!==200) return;
      try {
        var d=JSON.parse(req.responseText), c=d.current, day=d.daily;
        Pebble.sendAppMessage({
          Temperature: Math.round(c.temperature_2m)+'°',
          High: Math.round(day.temperature_2m_max[0])+'°',
          Low: Math.round(day.temperature_2m_min[0])+'°',
          Sunrise: hhmm(day.sunrise[0]), Sunset: hhmm(day.sunset[0]),
          WeatherStatus: 'Weather code '+c.weather_code
        });
        lastFetch=Date.now();
      } catch(e) { console.log('Weather parse: '+e); }
    };
    req.send();
  },function(err) { console.log('Location unavailable: '+err.message); },{timeout:15000,maximumAge:600000});
}
Pebble.addEventListener('ready',fetchWeather);
Pebble.addEventListener('appmessage',fetchWeather);
