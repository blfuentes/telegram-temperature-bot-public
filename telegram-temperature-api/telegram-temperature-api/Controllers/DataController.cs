using Microsoft.AspNetCore.Mvc;
using Microsoft.Extensions.Caching.Memory;
using ScottPlot;
using System.Text.Json;
using Telegram.Bot;
using Telegram.Bot.Types;
using telegram_temperature_api.Models;

namespace telegram_temperature_api.Controllers
{
    [ApiController]
    [Route("[controller]")]
    public class DataController : ControllerBase
    {
        private readonly IMemoryCache _memoryCache;

        private readonly ILogger<DataController> _logger;

        private readonly string _cacheKey = "WeatherInfo";

        private readonly ITelegramBotClient _botClient;


        public DataController(IMemoryCache memoryCache, ITelegramBotClient botClient, ILogger<DataController> logger)
        {
            _memoryCache = memoryCache;
            _botClient = botClient;
            _logger = logger;
        }

        [HttpGet]
        public async Task<IActionResult> Get()
        {
            _logger.LogInformation("API called from {CallerIp}", HttpContext.Connection.RemoteIpAddress);
            if (!_memoryCache.TryGetValue(_cacheKey, out WeatherInfo[] weatherInfo))
                return NotFound();

            return Ok(weatherInfo);
        }

        [HttpPost]
        public async Task<IActionResult> Post([FromBody] WeatherInfo weatherInfo)
        {
            _logger.LogInformation("API called from {CallerIp}", HttpContext.Connection.RemoteIpAddress);
            _logger.LogInformation("Weather info {WeatherInfo}", JsonSerializer.Serialize(weatherInfo));

            WeatherInfo[] historical;
            if (!_memoryCache.TryGetValue(_cacheKey, out historical))
            {
                historical = [weatherInfo];
            }
            else
            {
                historical = [..historical, weatherInfo];
            }
            _memoryCache.Set(_cacheKey, historical, TimeSpan.FromMinutes(30));

            return Ok();
        }

        [HttpGet]
        [Route("graphics")]
        public async Task<IActionResult> GetGraphics(int clientId, int deviceId)
        {
            if (!_memoryCache.TryGetValue(_cacheKey, out WeatherInfo[] weatherInfo))
                return NotFound();

            var filtered = weatherInfo.Where(w => w.UserId == deviceId);

            if (!filtered.Any())
                return NotFound();

            int[] dates = Enumerable.Range(0, filtered.Count()).ToArray();
            float[] temperatures = filtered.Select(w => w.Temperature).ToArray();
            float[] humidities = filtered.Select(w => w.Humidity).ToArray();

            ScottPlot.Plot myPlot = new ScottPlot.Plot();
            
            var temps = myPlot.Add.Scatter(dates, temperatures, color: Colors.Red);
            temps.LegendText = "Temperature";
            var humids = myPlot.Add.Scatter(dates, humidities, color: Colors.Blue);
            humids.LegendText = "Humidity";

            myPlot.Title($"Historical data for {filtered.First().UserName}");
            myPlot.ShowLegend();

            byte[] myByteArray = myPlot.GetImageBytes(600, 400);
            MemoryStream stream = new MemoryStream(myByteArray);
            await _botClient.SendPhotoAsync(clientId, InputFile.FromStream(stream));

            return Ok();
        }
    }
}
