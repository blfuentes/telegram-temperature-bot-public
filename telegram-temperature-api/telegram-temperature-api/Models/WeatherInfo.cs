namespace telegram_temperature_api.Models;

public class WeatherInfo
{
    public long UserId { get; set; }
    public string UserName { get; set; }
    public float Temperature { get; set; }
    public float Humidity { get; set; }
    public DateTime Time { get; set; }
}
