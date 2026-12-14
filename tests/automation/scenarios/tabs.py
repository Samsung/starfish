FIXTURE = 'navigation/index.html'
def run(b, origin):
    original = next(tab['tabId'] for tab in b.call('tab', 'list')['tabs'] if tab['active'])
    b.call('tab', 'new', origin + 'navigation/destination.html')
    b.call('wait', '#destination')
    b.expect_text('#destination', 'Destination reached')
    b.call('tab', original)
    b.expect_text('h1', 'Navigation fixture')
