using System.Collections.Specialized;
using System.Text;
using Newtonsoft.Json.Linq;
using Rocket_Swap;

internal static class LocalShopSafetyTests
{
    private static void Check(bool condition, string message)
    {
        if (!condition) throw new Exception("LocalShopSafetyTests: " + message);
    }

    internal static void Run()
    {
        string root = Path.Combine(Path.GetTempPath(), "rs-shop-safety-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        try
        {
            string settingsPath = Path.Combine(root, "settings.json");
            string balancePath = Path.Combine(root, "fake-wallet-balance.json");
            string registryPath = Path.Combine(root, "products.json");
            string pendingPath = Path.Combine(root, "pending.json");
            string token = "0123456789abcdef0123456789abcdef";

            NameValueCollection ValidHeaders() => new() { ["PsyInventoryToken"] = token };

            byte[] MakePurchaseBody(int currencyId, int amount, int shopId = 10, int costId = 20) =>
                Encoding.UTF8.GetBytes(new JObject
                {
                    ["ShopID"] = shopId,
                    ["ShopItemCostID"] = costId,
                    ["Count"] = 1,
                    ["ExpectedPrice"] = new JArray(new JObject { ["Id"] = currencyId, ["Amount"] = amount })
                }.ToString());

            // 1. Disabled at launch: never intercepts real purchases.
            File.WriteAllText(settingsPath, "{\"creditsEnabled\":false,\"creditsAmount\":0,\"tournamentCreditsEnabled\":false,\"tournamentCreditsAmount\":0}");
            using (var relay = new ProductDeliveryRelay(pendingPath, registryPath, (_, _) => { }))
            {
                relay.InventoryCapability = () => token;
                relay.AppearanceSettingsPath = settingsPath;
                relay.LocalWalletBalancePath = balancePath;
                bool handled = relay.TryHandleLocalShopPurchase(
                    "Shops/PurchaseItemFromShop 2", ValidHeaders(), MakePurchaseBody(13, 500),
                    out _, out _, out _, out _);
                Check(!handled, "Disabled fake credits should not intercept purchases.");
            }

            // 2. Enabled at launch -> stays latched even if settings.json is toggled off, damaged, or locked mid-session.
            string initialSettings = "{\"creditsEnabled\":true,\"creditsAmount\":2000,\"tournamentCreditsEnabled\":false,\"tournamentCreditsAmount\":0,\"headlightsColor\":\"112233\"}";
            File.WriteAllText(settingsPath, initialSettings);
            using (var relay = new ProductDeliveryRelay(pendingPath, registryPath, (_, _) => { }))
            {
                relay.InventoryCapability = () => token;
                relay.AppearanceSettingsPath = settingsPath;
                relay.LocalWalletBalancePath = balancePath;

                // First purchase latches the session and writes balance only to fake-wallet-balance.json.
                bool handled = relay.TryHandleLocalShopPurchase(
                    "Shops/PurchaseItemFromShop 2", ValidHeaders(), MakePurchaseBody(13, 500),
                    out int status, out _, out _, out byte[] resp);
                Check(handled && status == 200, "Initial local purchase failed.");
                var doc = JObject.Parse(Encoding.UTF8.GetString(resp));
                Check(doc["Error"] == null, "Initial local purchase returned unexpected error: " + doc);

                // Appearance/settings.json must NOT have been rewritten by TitleProxyHost.
                Check(File.ReadAllText(settingsPath) == initialSettings, "TitleProxyHost overwrote Appearance/settings.json.");
                Check(File.Exists(balancePath), "fake-wallet-balance.json was not written.");
                var balDoc = JObject.Parse(File.ReadAllText(balancePath));
                Check(balDoc.Value<int>("creditsAmount") == 1500, "Balance file did not persist remaining credits (expected 1500).");

                // Mid-session toggle OFF in settings.json: must STILL stay local and never forward to Psyonix!
                File.WriteAllText(settingsPath, "{\"creditsEnabled\":false,\"creditsAmount\":0,\"tournamentCreditsEnabled\":false,\"tournamentCreditsAmount\":0}");
                handled = relay.TryHandleLocalShopPurchase(
                    "Shops/PurchaseItemFromShop 2", ValidHeaders(), MakePurchaseBody(13, 400),
                    out status, out _, out _, out resp);
                Check(handled && status == 200, "Toggling settings.json off mid-session allowed purchase to fall through to Psyonix.");
                doc = JObject.Parse(Encoding.UTF8.GetString(resp));
                Check(doc["Error"] == null, "Latched mid-session purchase returned unexpected error.");

                // Mid-session corrupt settings.json: must STILL stay local!
                File.WriteAllText(settingsPath, "{not-valid-json");
                handled = relay.TryHandleLocalShopPurchase(
                    "Shops/PurchaseItemFromShop 2", ValidHeaders(), MakePurchaseBody(13, 100),
                    out status, out _, out _, out resp);
                Check(handled && status == 200, "Corrupted settings.json mid-session allowed purchase to fall through.");

                // Unreadable request body while fake credits are active: MUST cancel locally with Error, never return false!
                handled = relay.TryHandleLocalShopPurchase(
                    "Shops/PurchaseItemFromShop 2", ValidHeaders(), Encoding.UTF8.GetBytes("not-json"),
                    out status, out _, out _, out resp);
                Check(handled, "Unreadable purchase body fell through to Psyonix while fake credits were active.");
                Check(JObject.Parse(Encoding.UTF8.GetString(resp))["Error"] != null, "Unreadable purchase body did not return an Error payload.");

                // Missing/unidentified currency while fake credits are active: MUST cancel locally with Error!
                handled = relay.TryHandleLocalShopPurchase(
                    "Shops/PurchaseItemFromShop 2", ValidHeaders(), Encoding.UTF8.GetBytes("{\"ShopID\":10,\"ShopItemCostID\":999}"),
                    out status, out _, out _, out resp);
                Check(handled, "Unidentified currency fell through to Psyonix while fake credits were active.");
                Check(JObject.Parse(Encoding.UTF8.GetString(resp))["Error"] != null, "Unidentified currency did not return an Error payload.");

                // Missing token while fake credits are active: MUST cancel locally with Error!
                handled = relay.TryHandleLocalShopPurchase(
                    "Shops/PurchaseItemFromShop 2", new NameValueCollection(), MakePurchaseBody(13, 100),
                    out status, out _, out _, out resp);
                Check(handled, "Missing token fell through to Psyonix while fake credits were active.");
                Check(JObject.Parse(Encoding.UTF8.GetString(resp))["Error"] != null, "Missing token did not return an Error payload.");

                // Esports tokens / unknown currency while fake credits are active: MUST cancel locally with Error!
                handled = relay.TryHandleLocalShopPurchase(
                    "Shops/PurchaseItemFromShop 2", ValidHeaders(), MakePurchaseBody(10, 300),
                    out status, out _, out _, out resp);
                Check(handled, "Esports token purchase fell through to Psyonix while fake credits were active.");
                Check(JObject.Parse(Encoding.UTF8.GetString(resp))["Error"] != null, "Esports token purchase did not return an Error payload.");

                // 3. IsTournamentCurrencyId must NOT accept arbitrary unknown currency IDs.
                Check(!relay.IsTournamentCurrencyId(999), "Unknown currency ID 999 was falsely treated as tournament currency.");
                Check(!relay.IsTournamentCurrencyId(13), "Credits ID 13 was falsely treated as tournament currency.");
                Check(!relay.IsTournamentCurrencyId(10), "Esports ID 10 was falsely treated as tournament currency.");
            }

            Console.WriteLine("PASS: LocalShopSafetyTests (latched session, fail-closed errors, separate balance file, strict tournament currency ID).");
        }
        finally
        {
            try { Directory.Delete(root, true); } catch { }
        }
    }
}
