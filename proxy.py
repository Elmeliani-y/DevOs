#!/usr/bin/env python3
import urllib.request, urllib.parse, re
import http.server
import socketserver

PORT = 8080

class DevOSProxy(http.server.SimpleHTTPRequestHandler):
    def do_GET(self):
        if self.path.startswith('/search?q='):
            # Parse the search query
            query = self.path.split('=', 1)[1]
            query_decoded = urllib.parse.unquote_plus(query)
            
            print(f"[*] DevOS is searching for: '{query_decoded}'")
            
            # Forward the query to DuckDuckGo Lite API
            url = "https://lite.duckduckgo.com/lite/"
            data = urllib.parse.urlencode({'q': query_decoded}).encode('utf-8')
            req = urllib.request.Request(url, data=data, headers={'User-Agent': 'DevOS-Proxy/1.0'})
            
            try:
                # Fetch raw HTML from the search engine
                html = urllib.request.urlopen(req).read().decode('utf-8')
                
                # Regex scrape the results
                # DDG Lite format: <a rel="nofollow" href="http..." class="result-url">Title</a>
                links = re.findall(r'<a rel="nofollow" href="([^"]+)" class="result-url">([^<]+)</a>', html)
                
                # Build a response string in DevOS Markdown format!
                out = "=Google / Real Web Results\n \n"
                out += f"-Query: {query_decoded}\n \n"
                
                for href, text in links[:10]:
                    out += f">{href}   {text.strip()}\n"
                
                if not links:
                    out += "No results found. (Or search engine blocked us)\n"
                    
            except Exception as e:
                out = f"=Search Error\n \nCould not reach the global internet.\nError: {str(e)}\n"
            
            # Send the DevOS-formatted markdown back to QEMU!
            self.send_response(200)
            self.send_header('Content-Type', 'text/plain')
            self.end_headers()
            self.wfile.write(out.encode('utf-8'))
            return
            
        else:
            self.send_response(404)
            self.end_headers()

# To use this, you must run it before you start QEMU!
print("====================================")
print(f"DevOS Search Proxy running on port {PORT}")
print("1) Keep this script running in the background.")
print("2) Boot DevOS in QEMU.")
print("3) Type anything into the browser URL bar! (e.g. 'hello world')")
print("====================================")

with socketserver.TCPServer(("0.0.0.0", PORT), DevOSProxy) as httpd:
    httpd.serve_forever()
